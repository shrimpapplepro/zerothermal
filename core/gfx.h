// A small float-RGB canvas with anti-aliased primitives. Everything takes
// float coordinates (pixel centres at +0.5), so moving things glide instead of
// snapping a pixel at a time. toRGB565() dithers on the way out, so gradients
// stay smooth on the 16-bit panel.
//
// A canvas can carry an alpha plane (a layer: premultiplied colour over
// transparent black) and can hand out views: canvases that share the pixels
// but have their own clip, so threads can draw separate bands at once.
#pragma once
#include <stdint.h>

#include <vector>

namespace zc {

struct Col {
    float r = 0, g = 0, b = 0;
    Col operator*(float k) const { return {r * k, g * k, b * k}; }
    Col operator+(const Col& o) const { return {r + o.r, g + o.g, b + o.b}; }
    Col operator-(const Col& o) const { return {r - o.r, g - o.g, b - o.b}; }
    Col operator*(const Col& o) const { return {r * o.r, g * o.g, b * o.b}; }
};
inline Col rgb(int r, int g, int b) { return {r / 255.0f, g / 255.0f, b / 255.0f}; }
inline Col hex(uint32_t v) { return rgb((v >> 16) & 255, (v >> 8) & 255, v & 255); }
inline Col mix(const Col& a, const Col& b, float t) { return a + (b - a) * t; }
Col hsv(float h, float s, float v);  // h in turns (0..1)

// Flush denormals to zero on this thread. Light that fades by a factor every
// frame ends up denormal, and the A53 is very slow with those.
inline void flushDenormals() {
#if defined(__aarch64__)
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" ::"r"(fpcr | (1ULL << 24)));
#endif
}

class Canvas {
public:
    int w = 0, h = 0;

    Canvas() = default;
    Canvas(int w_, int h_, bool withAlpha = false) { resize(w_, h_, withAlpha); }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;
    void resize(int w_, int h_, bool withAlpha = false);
    // Same pixels, own clip (full canvas to start with).
    void viewOf(const Canvas& o);

    void clear(Col c);
    void clearLayer();  // transparent black (layers)
    Col* row(int y) { return data_ + (size_t)y * w; }
    const Col* row(int y) const { return data_ + (size_t)y * w; }
    Col* data() { return data_; }
    const float* alphaRow(int y) const { return alpha_ ? alpha_ + (size_t)y * w : nullptr; }
    bool hasAlpha() const { return alpha_ != nullptr; }
    size_t size() const { return (size_t)w * h; }

    // Clip in pixels, [x0, x1) x [y0, y1).
    void setClip(int x0, int y0, int x1, int y1);
    void clearClip();
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;

    // Paint c with coverage k at (x, y) -- no clip check.
    inline void put(int x, int y, const Col& c, float k) {
        size_t i = (size_t)y * w + x;
        Col& d = data_[i];
        if (k >= 1) {
            d = c;
            if (alpha_) alpha_[i] = 1;
        } else {
            d = d + (c - d) * k;
            if (alpha_) alpha_[i] += (1 - alpha_[i]) * k;
        }
    }
    inline void blend(int x, int y, const Col& c, float a) {
        if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1 || a <= 0) return;
        put(x, y, c, a);
    }
    inline void add(int x, int y, const Col& c, float a) {
        if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
        Col& d = data_[(size_t)y * w + x];
        d.r += c.r * a;
        d.g += c.g * a;
        d.b += c.b * a;
    }

    void fillRect(float x, float y, float rw, float rh, Col c, float a = 1);
    void fillCircle(float cx, float cy, float r, Col c, float a = 1);
    void fillEllipse(float cx, float cy, float rx, float ry, Col c, float a = 1);
    void ring(float cx, float cy, float r, float width, Col c, float a = 1);
    void line(float x0, float y0, float x1, float y1, float width, Col c, float a = 1);
    void roundRect(float x, float y, float rw, float rh, float r, Col c, float a = 1);
    void roundRectStroke(float x, float y, float rw, float rh, float r, float width, Col c, float a = 1);
    // A leaf blade from base (x0, y0) to tip (x1, y1), max half-width w. Shading
    // runs from `mid` along the midline to `rim` at the edge. tip: 1 = pointed,
    // 0.5 = round-ended (oval). base: 0.5 = rounded base, 1 = tapered.
    void leaf(float x0, float y0, float x1, float y1, float w, Col mid, Col rim, float a = 1, float tip = 1.0f,
              float base = 0.5f);
    void vgrad(float x, float y, float rw, float rh, Col top, Col bottom, float a = 1);
    // Additive soft blob: c * a * exp(-d^2 / (2 sigma^2)), out to 3 sigma.
    void glow(float cx, float cy, float sigma, Col c, float a = 1);
    // Darken/tint a region multiplicatively.
    void multiply(float x, float y, float rw, float rh, Col c);

    // Separable box blur of a region, `passes` times (3 ~ gaussian).
    void blur(int x0, int y0, int x1, int y1, int radius, int passes = 2);

    // This = layer over this, rows [y0, y1). The layer is premultiplied with alpha.
    void composite(const Canvas& layer, int y0, int y1, int x0 = 0, int x1 = -1);
    void copyRows(const Canvas& src, int y0, int y1);

    void toRGB565(uint16_t* out) const { toRGB565Rows(out, 0, h); }
    // Optional per-pixel finish on the way out: c = (c + (1 - c) * white[i] * whiteK) * mul[i].
    void toRGB565Rows(uint16_t* out, int y0, int y1, const float* white = nullptr, float whiteK = 0,
                      const float* mul = nullptr) const;

private:
    std::vector<Col> own_;
    std::vector<float> ownAlpha_;
    Col* data_ = nullptr;
    float* alpha_ = nullptr;
};

}  // namespace zc
