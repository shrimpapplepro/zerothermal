#include "gfx.h"

#include <math.h>
#include <string.h>

#include <algorithm>

namespace zc {

namespace {
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline int ifloor(float v) { return (int)floorf(v); }
}  // namespace

Col hsv(float h, float s, float v) {
    h = h - floorf(h);
    float r = fabsf(h * 6 - 3) - 1, g = 2 - fabsf(h * 6 - 2), b = 2 - fabsf(h * 6 - 4);
    r = clamp01(r), g = clamp01(g), b = clamp01(b);
    return Col{((r - 1) * s + 1) * v, ((g - 1) * s + 1) * v, ((b - 1) * s + 1) * v};
}

void Canvas::resize(int w_, int h_, bool withAlpha) {
    w = w_;
    h = h_;
    own_.assign((size_t)w * h, Col{});
    data_ = own_.data();
    if (withAlpha) {
        ownAlpha_.assign((size_t)w * h, 0.0f);
        alpha_ = ownAlpha_.data();
    } else {
        ownAlpha_.clear();
        alpha_ = nullptr;
    }
    clearClip();
}

void Canvas::viewOf(const Canvas& o) {
    own_.clear();
    ownAlpha_.clear();
    w = o.w;
    h = o.h;
    data_ = o.data_;
    alpha_ = o.alpha_;
    clearClip();
}

void Canvas::clear(Col c) {
    std::fill(data_, data_ + size(), c);
    if (alpha_) std::fill(alpha_, alpha_ + size(), 1.0f);
}

void Canvas::clearLayer() {
    memset((void*)data_, 0, sizeof(Col) * size());
    if (alpha_) memset(alpha_, 0, sizeof(float) * size());
}

void Canvas::setClip(int x0, int y0, int x1, int y1) {
    cx0 = std::max(0, x0);
    cy0 = std::max(0, y0);
    cx1 = std::min(w, x1);
    cy1 = std::min(h, y1);
}

void Canvas::clearClip() { cx0 = 0, cy0 = 0, cx1 = w, cy1 = h; }

void Canvas::fillRect(float x, float y, float rw, float rh, Col c, float a) {
    if (rw <= 0 || rh <= 0 || a <= 0) return;
    float x1 = x + rw, y1 = y + rh;
    int ix0 = std::max(cx0, ifloor(x)), ix1 = std::min(cx1 - 1, ifloor(x1 - 1e-4f));
    int iy0 = std::max(cy0, ifloor(y)), iy1 = std::min(cy1 - 1, ifloor(y1 - 1e-4f));
    for (int py = iy0; py <= iy1; py++) {
        float cy = std::min((float)py + 1, y1) - std::max((float)py, y);
        if (cy <= 0) continue;
        for (int pxx = ix0; pxx <= ix1; pxx++) {
            float cx = std::min((float)pxx + 1, x1) - std::max((float)pxx, x);
            float k = a * cx * cy;
            if (k > 0) put(pxx, py, c, k);
        }
    }
}

void Canvas::fillCircle(float cx, float cy, float r, Col c, float a) {
    if (r <= 0) return;
    if (r < 0.75f) {  // tiny: an area-equivalent square keeps its weight right
        float s = r * 1.7725f;
        fillRect(cx - s * 0.5f, cy - s * 0.5f, s, s, c, a);
        return;
    }
    int x0 = std::max(cx0, ifloor(cx - r - 1)), x1 = std::min(cx1 - 1, ifloor(cx + r + 1));
    int y0 = std::max(cy0, ifloor(cy - r - 1)), y1 = std::min(cy1 - 1, ifloor(cy + r + 1));
    const float in2 = (r - 0.5f) > 0 ? (r - 0.5f) * (r - 0.5f) : 0, out2 = (r + 0.5f) * (r + 0.5f);
    for (int y = y0; y <= y1; y++) {
        float dy = y + 0.5f - cy;
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx;
            float d2 = dx * dx + dy * dy;
            if (d2 >= out2) continue;
            float k = d2 <= in2 ? a : clamp01(r + 0.5f - sqrtf(d2)) * a;
            if (k > 0) put(x, y, c, k);
        }
    }
}

void Canvas::fillEllipse(float cx, float cy, float rx, float ry, Col c, float a) {
    if (rx <= 0 || ry <= 0) return;
    if (fabsf(rx - ry) < 0.01f) return fillCircle(cx, cy, rx, c, a);
    float m = std::min(rx, ry);
    if (m < 0.6f) {  // thin: keep its weight
        a *= m / 0.6f;
        if (rx < 0.6f) rx = 0.6f;
        if (ry < 0.6f) ry = 0.6f;
        m = 0.6f;
    }
    int x0 = std::max(cx0, ifloor(cx - rx - 1)), x1 = std::min(cx1 - 1, ifloor(cx + rx + 1));
    int y0 = std::max(cy0, ifloor(cy - ry - 1)), y1 = std::min(cy1 - 1, ifloor(cy + ry + 1));
    float irx = 1.0f / rx, iry = 1.0f / ry;
    // q = normalised radius; the edge band is |q - 1| * m < 0.5
    float qin = 1.0f - 0.5f / m, qout = 1.0f + 0.5f / m;
    float qin2 = qin > 0 ? qin * qin : 0, qout2 = qout * qout;
    for (int y = y0; y <= y1; y++) {
        float dy = (y + 0.5f - cy) * iry;
        for (int x = x0; x <= x1; x++) {
            float dx = (x + 0.5f - cx) * irx;
            float q2 = dx * dx + dy * dy;
            if (q2 >= qout2) continue;
            float k = q2 <= qin2 ? a : clamp01(0.5f - (sqrtf(q2) - 1.0f) * m) * a;
            if (k > 0) put(x, y, c, k);
        }
    }
}

void Canvas::ring(float cx, float cy, float r, float width, Col c, float a) {
    float hw = width * 0.5f;
    int x0 = std::max(cx0, ifloor(cx - r - hw - 1)), x1 = std::min(cx1 - 1, ifloor(cx + r + hw + 1));
    int y0 = std::max(cy0, ifloor(cy - r - hw - 1)), y1 = std::min(cy1 - 1, ifloor(cy + r + hw + 1));
    for (int y = y0; y <= y1; y++) {
        float dy = y + 0.5f - cy;
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx;
            float d = fabsf(sqrtf(dx * dx + dy * dy) - r);
            float k = clamp01(hw + 0.5f - d) * a;
            if (k > 0) put(x, y, c, k);
        }
    }
}

void Canvas::line(float x0, float y0, float x1, float y1, float width, Col c, float a) {
    if (width < 1.0f) {  // hairline: full width 1, lighter
        a *= width;
        width = 1.0f;
    }
    float hw = width * 0.5f;
    int bx0 = std::max(cx0, ifloor(std::min(x0, x1) - hw - 1)), bx1 = std::min(cx1 - 1, ifloor(std::max(x0, x1) + hw + 1));
    int by0 = std::max(cy0, ifloor(std::min(y0, y1) - hw - 1)), by1 = std::min(cy1 - 1, ifloor(std::max(y0, y1) + hw + 1));
    if (bx0 > bx1 || by0 > by1) return;
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    float inv = len2 > 1e-8f ? 1.0f / len2 : 0;
    const float out2 = (hw + 0.5f) * (hw + 0.5f);
    const float in2 = hw > 0.5f ? (hw - 0.5f) * (hw - 0.5f) : 0;
    for (int y = by0; y <= by1; y++) {
        float py = y + 0.5f - y0;
        for (int x = bx0; x <= bx1; x++) {
            float pxx = x + 0.5f - x0;
            float t = clamp01((pxx * vx + py * vy) * inv);
            float dx = pxx - vx * t, dy = py - vy * t;
            float d2 = dx * dx + dy * dy;
            if (d2 >= out2) continue;
            float k = d2 <= in2 ? a : clamp01(hw + 0.5f - sqrtf(d2)) * a;
            if (k > 0) put(x, y, c, k);
        }
    }
}

static inline float rrDist(float px, float py, float x, float y, float rw, float rh, float r) {
    // signed distance to a rounded rect
    float hx = rw * 0.5f, hy = rh * 0.5f;
    float qx = fabsf(px - (x + hx)) - (hx - r), qy = fabsf(py - (y + hy)) - (hy - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

void Canvas::roundRect(float x, float y, float rw, float rh, float r, Col c, float a) {
    r = std::min(r, std::min(rw, rh) * 0.5f);
    int x0 = std::max(cx0, ifloor(x)), x1 = std::min(cx1 - 1, ifloor(x + rw));
    int y0 = std::max(cy0, ifloor(y)), y1 = std::min(cy1 - 1, ifloor(y + rh));
    for (int py = y0; py <= y1; py++)
        for (int pxx = x0; pxx <= x1; pxx++) {
            float d = rrDist(pxx + 0.5f, py + 0.5f, x, y, rw, rh, r);
            float k = clamp01(0.5f - d) * a;
            if (k > 0) put(pxx, py, c, k);
        }
}

void Canvas::roundRectStroke(float x, float y, float rw, float rh, float r, float width, Col c, float a) {
    r = std::min(r, std::min(rw, rh) * 0.5f);
    float hw = width * 0.5f;
    int x0 = std::max(cx0, ifloor(x - hw - 1)), x1 = std::min(cx1 - 1, ifloor(x + rw + hw + 1));
    int y0 = std::max(cy0, ifloor(y - hw - 1)), y1 = std::min(cy1 - 1, ifloor(y + rh + hw + 1));
    for (int py = y0; py <= y1; py++) {
        bool inner = py > y + hw + r + 1 && py < y + rh - hw - r - 1;
        for (int pxx = x0; pxx <= x1; pxx++) {
            if (inner && pxx > x + hw + 1 && pxx < x + rw - hw - 2) {  // the hollow middle: skip ahead
                pxx = (int)(x + rw - hw - 2);
                continue;
            }
            float d = fabsf(rrDist(pxx + 0.5f, py + 0.5f, x, y, rw, rh, r));
            float k = clamp01(hw + 0.5f - d) * a;
            if (k > 0) put(pxx, py, c, k);
        }
    }
}

void Canvas::leaf(float x0, float y0, float x1, float y1, float w, Col mid, Col rim, float a, float tip, float base) {
    float vx = x1 - x0, vy = y1 - y0;
    float len = sqrtf(vx * vx + vy * vy);
    if (len < 0.3f || w <= 0) return;
    if (w < 0.5f) {  // too thin to have a shape: a short line
        line(x0, y0, x1, y1, w * 2, mid, a);
        return;
    }
    float ux = vx / len, uy = vy / len;
    // profile f(t) = t^base * (1-t)^tip, normalised to a peak of 1
    float tm = base / (base + tip);
    float norm = 1.0f / (powf(tm, base) * powf(1 - tm, tip));
    int bx0 = std::max(cx0, ifloor(std::min(x0, x1) - w - 1)), bx1 = std::min(cx1 - 1, ifloor(std::max(x0, x1) + w + 1));
    int by0 = std::max(cy0, ifloor(std::min(y0, y1) - w - 1)), by1 = std::min(cy1 - 1, ifloor(std::max(y0, y1) + w + 1));
    for (int y = by0; y <= by1; y++) {
        float py = y + 0.5f - y0;
        for (int x = bx0; x <= bx1; x++) {
            float pxx = x + 0.5f - x0;
            float along = pxx * ux + py * uy, across = fabsf(-pxx * uy + py * ux);
            float t = along / len;
            if (t <= -0.05f || t >= 1.05f) continue;
            float tc = clamp01(t);
            float hw = w * norm * powf(tc, base) * powf(1 - tc, tip);
            float cov = clamp01(hw + 0.5f - across);
            // round off the ends
            cov *= clamp01(along + 0.5f) * clamp01(len - along + 0.5f);
            if (cov <= 0) continue;
            float e = hw > 0.01f ? clamp01(across / hw) : 1.0f;
            put(x, y, mix(mid, rim, e * e), cov * a);
        }
    }
}

void Canvas::vgrad(float x, float y, float rw, float rh, Col top, Col bottom, float a) {
    int iy0 = std::max(cy0, ifloor(y)), iy1 = std::min(cy1 - 1, ifloor(y + rh - 1e-4f));
    for (int py = iy0; py <= iy1; py++) {
        float t = clamp01((py + 0.5f - y) / rh);
        float cy = std::min((float)py + 1, y + rh) - std::max((float)py, y);
        fillRect(x, (float)py, rw, 1, mix(top, bottom, t), a * cy);
    }
}

void Canvas::glow(float cx, float cy, float sigma, Col c, float a) {
    float R = sigma * 3.0f;
    int x0 = std::max(cx0, ifloor(cx - R)), x1 = std::min(cx1 - 1, ifloor(cx + R));
    int y0 = std::max(cy0, ifloor(cy - R)), y1 = std::min(cy1 - 1, ifloor(cy + R));
    float k = -0.5f / (sigma * sigma);
    for (int y = y0; y <= y1; y++) {
        float dy = y + 0.5f - cy;
        Col* rw = row(y);
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx;
            float e = expf((dx * dx + dy * dy) * k) * a;
            Col& p = rw[x];
            p.r += c.r * e;
            p.g += c.g * e;
            p.b += c.b * e;
        }
    }
}

void Canvas::multiply(float x, float y, float rw, float rh, Col c) {
    int ix0 = std::max(cx0, ifloor(x)), ix1 = std::min(cx1 - 1, ifloor(x + rw - 1e-4f));
    int iy0 = std::max(cy0, ifloor(y)), iy1 = std::min(cy1 - 1, ifloor(y + rh - 1e-4f));
    for (int py = iy0; py <= iy1; py++) {
        Col* r = row(py);
        for (int pxx = ix0; pxx <= ix1; pxx++) r[pxx] = r[pxx] * c;
    }
}

void Canvas::blur(int x0, int y0, int x1, int y1, int radius, int passes) {
    x0 = std::max(0, x0), y0 = std::max(0, y0), x1 = std::min(w, x1), y1 = std::min(h, y1);
    if (x1 - x0 < 2 || y1 - y0 < 2 || radius < 1) return;
    std::vector<Col> tmp(std::max(x1 - x0, y1 - y0) + 2 * radius + 2);
    const float inv = 1.0f / (2 * radius + 1);
    for (int pass = 0; pass < passes; pass++) {
        for (int y = y0; y < y1; y++) {  // horizontal, edges clamped
            Col* r = row(y);
            int n = x1 - x0;
            for (int i = 0; i < n + 2 * radius; i++) tmp[i] = r[x0 + std::min(n - 1, std::max(0, i - radius))];
            Col acc{};
            for (int i = 0; i < 2 * radius + 1; i++) acc = acc + tmp[i];
            for (int i = 0; i < n; i++) {
                r[x0 + i] = acc * inv;
                acc = acc + tmp[i + 2 * radius + 1 < n + 2 * radius ? i + 2 * radius + 1 : n + 2 * radius - 1] - tmp[i];
            }
        }
        for (int x = x0; x < x1; x++) {  // vertical
            int n = y1 - y0;
            for (int i = 0; i < n + 2 * radius; i++) tmp[i] = data_[(size_t)(y0 + std::min(n - 1, std::max(0, i - radius))) * w + x];
            Col acc{};
            for (int i = 0; i < 2 * radius + 1; i++) acc = acc + tmp[i];
            for (int i = 0; i < n; i++) {
                data_[(size_t)(y0 + i) * w + x] = acc * inv;
                acc = acc + tmp[i + 2 * radius + 1 < n + 2 * radius ? i + 2 * radius + 1 : n + 2 * radius - 1] - tmp[i];
            }
        }
    }
}

void Canvas::composite(const Canvas& layer, int y0, int y1, int x0, int x1) {
    if (x1 < 0) x1 = w;
    for (int y = y0; y < y1; y++) {
        Col* d = row(y);
        const Col* s = layer.row(y);
        const float* a = layer.alphaRow(y);
        for (int x = x0; x < x1; x++) d[x] = d[x] * (1 - a[x]) + s[x];  // a = 0 with colour: additive light
    }
}

void Canvas::copyRows(const Canvas& src, int y0, int y1) {
    memcpy((void*)row(y0), src.row(y0), sizeof(Col) * (size_t)w * (y1 - y0));
}

void Canvas::toRGB565Rows(uint16_t* out, int y0, int y1, const float* white, float whiteK, const float* mul) const {
    // 4x4 Bayer, scaled to one 565 step (1/31 for red/blue, 1/63 for green).
    static const float kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    for (int y = y0; y < y1; y++) {
        const Col* r = row(y);
        uint16_t* o = out + (size_t)y * w;
        const float* wh = white ? white + (size_t)y * w : nullptr;
        const float* mu = mul ? mul + (size_t)y * w : nullptr;
        for (int x = 0; x < w; x++) {
            float d = (kBayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.0f;
            Col c{clamp01(r[x].r), clamp01(r[x].g), clamp01(r[x].b)};
            if (wh) {
                float k = wh[x] * whiteK;
                c = c + (Col{1, 1, 1} - c) * k;
            }
            if (mu) c = c * mu[x];
            int R = (int)(c.r * 31.0f + d);
            int G = (int)(c.g * 63.0f + d);
            int B = (int)(c.b * 31.0f + d);
            if (R > 31) R = 31;
            if (G > 63) G = 63;
            if (B > 31) B = 31;
            o[x] = (uint16_t)((R << 11) | (G << 5) | B);
        }
    }
}

}  // namespace zc
