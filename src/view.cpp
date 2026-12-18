#include "view.h"

#include "platform.h"

#include <math.h>

#include <algorithm>
#include <vector>

namespace view {

using zc::Col;

namespace {

struct Lut {
    Col c[256];
};

Lut makeLut(std::initializer_list<uint32_t> stops) {
    std::vector<Col> s;
    for (uint32_t h : stops) {
        Col c = zc::hex(h);
        // sRGB -> roughly linear, since the canvas blends in linear-ish space
        s.push_back({c.r * c.r, c.g * c.g, c.b * c.b});
    }
    Lut l;
    for (int i = 0; i < 256; i++) {
        float t = i / 255.0f * (s.size() - 1);
        int k = std::min((int)t, (int)s.size() - 2);
        l.c[i] = zc::mix(s[k], s[k + 1], t - k);
        l.c[i] = {sqrtf(l.c[i].r), sqrtf(l.c[i].g), sqrtf(l.c[i].b)};
    }
    return l;
}

const Lut& lut(int p) {
    static const Lut luts[kPalettes] = {
        makeLut({0x000000, 0x1B0C4A, 0x5B0F8C, 0xA3238C, 0xDB4C3E, 0xF4901A, 0xFBD23F, 0xFFFFFF}),
        makeLut({0x10106A, 0x1F5FE0, 0x18C8E0, 0x2FD86A, 0xE8E030, 0xF07A18, 0xD81E1E}),
        makeLut({0x000000, 0xFFFFFF}),
        makeLut({0xFFFFFF, 0x000000}),
    };
    return luts[p];
}

const Lut& depthLut() {
    static const Lut l = makeLut({0xD8241C, 0xF57A1E, 0xF2D03C, 0x8EE04A, 0x22C4B8, 0x3A7CF0, 0x34238C});
    return l;
}

inline Col pick(const Lut& l, float k) {
    int i = (int)(k * 255 + 0.5f);
    return l.c[i < 0 ? 0 : i > 255 ? 255 : i];
}
// Palettes start at black; over shaded geometry that hides the cool parts.
inline Col lift(const Col& c) { return c * 0.78f + Col{0.2f, 0.21f, 0.24f}; }

constexpr float kDeg = (float)M_PI / 180;
constexpr float kDepthHalfH = 35 * kDeg, kDepthHalfV = 30 * kDeg;  // A010: 70 x 60

}  // namespace

const char* paletteName(int p) {
    static const char* n[] = {"Iron", "Rainbow", "White hot", "Black hot"};
    return n[p];
}
Col thermalColor(int p, float k) { return pick(lut(p), k); }
Col depthColor(float k) { return pick(depthLut(), k); }

float sampleThermal(const sensors::Thermal& th, float x, float y, bool mirror) {
    if (mirror) x = mlx::kCols - 1 - x;
    x = std::min(std::max(x, 0.0f), (float)mlx::kCols - 1.001f);
    y = std::min(std::max(y, 0.0f), (float)mlx::kRows - 1.001f);
    int x0 = (int)x, y0 = (int)y;
    float fx = x - x0, fy = y - y0;
    const float* a = th.t + y0 * mlx::kCols + x0;
    float top = a[0] + (a[1] - a[0]) * fx;
    float bot = a[mlx::kCols] + (a[mlx::kCols + 1] - a[mlx::kCols]) * fx;
    return top + (bot - top) * fy;
}

void Range::track(float mn, float mx) {
    if (locked) return;
    float mid = (mn + mx) / 2, span = std::max(mx - mn, 3.0f);
    float tlo = mid - span / 2, thi = mid + span / 2;
    if (hi <= lo) lo = tlo, hi = thi;
    lo += (tlo - lo) * 0.35f;
    hi += (thi - hi) * 0.35f;
}

void drawThermal(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Thermal& th, const Range& r,
                 int palette, bool mirror) {
    const Lut& l = lut(palette);
    float inv = 1.0f / std::max(0.1f, r.hi - r.lo);
    float sx = (float)mlx::kCols / w, sy = (float)mlx::kRows / h;
    for (int j = 0; j < h; j++) {
        Col* row = cv.row(y + j) + x;
        float ty = (j + 0.5f) * sy - 0.5f;
        for (int i = 0; i < w; i++) {
            float t = sampleThermal(th, (i + 0.5f) * sx - 0.5f, ty, mirror);
            row[i] = pick(l, (t - r.lo) * inv);
        }
    }
}

void drawDepth(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Depth& d, float nearMm, float farMm) {
    if (d.rows <= 0) return;
    const Lut& l = depthLut();
    float inv = 1.0f / std::max(1.0f, farMm - nearMm);
    for (int j = 0; j < h; j++) {
        Col* row = cv.row(y + j) + x;
        int dy = std::min(d.rows - 1, j * d.rows / h);
        for (int i = 0; i < w; i++) {
            int dx = std::min(d.cols - 1, i * d.cols / w);
            uint16_t mm = d.mm[dy * d.cols + dx];
            row[i] = mm ? pick(l, (mm - nearMm) * inv) : Col{0.05f, 0.05f, 0.06f};
        }
    }
}

const char* lensName(int lens) { return lens ? "55°" : "110°"; }

bool depthToThermal(const Align& a, float u, float v, float& tu, float& tv) {
    float th = (a.lens ? 55 : 110) * 0.5f * kDeg, tvh = (a.lens ? 35 : 75) * 0.5f * kDeg;
    float kx = tanf(kDepthHalfH) / tanf(th), ky = tanf(kDepthHalfV) / tanf(tvh);
    tu = 0.5f + (u - 0.5f) * kx + a.dx;
    tv = 0.5f + (v - 0.5f) * ky + a.dy;
    return tu >= 0 && tu <= 1 && tv >= 0 && tv <= 1;
}

void drawFused(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Depth& d, const sensors::Thermal& th,
               bool haveThermal, const Range& r, int palette, bool mirror, const Align& al) {
    if (d.rows <= 0) return;
    const Lut& l = lut(palette);
    float inv = 1.0f / std::max(0.1f, r.hi - r.lo);
    for (int j = 0; j < h; j++) {
        Col* row = cv.row(y + j) + x;
        int dy = std::min(d.rows - 1, j * d.rows / h);
        int dy1 = std::min(d.rows - 1, dy + 1);
        for (int i = 0; i < w; i++) {
            int dx = std::min(d.cols - 1, i * d.cols / w), dx1 = std::min(d.cols - 1, dx + 1);
            uint16_t z = d.mm[dy * d.cols + dx];
            if (!z) {
                row[i] = {0.03f, 0.03f, 0.04f};
                continue;
            }
            // Shape from depth: light from the upper left, plus a little fog.
            float zx = d.mm[dy * d.cols + dx1], zy = d.mm[dy1 * d.cols + dx];
            if (!zx) zx = z;
            if (!zy) zy = z;
            float gx = (zx - z) / std::max(30.0f, z * 0.02f), gy = (zy - z) / std::max(30.0f, z * 0.02f);
            float shade = std::min(1.2f, std::max(0.25f, 0.8f - 0.35f * gx - 0.35f * gy));
            shade *= 1.0f - std::min(0.5f, z / 5000.0f);
            float u = (i + 0.5f) / w, v = (j + 0.5f) / h, tu, tv;
            Col c{0.55f, 0.58f, 0.62f};
            if (haveThermal && depthToThermal(al, u, v, tu, tv)) {
                float t = sampleThermal(th, tu * mlx::kCols - 0.5f, tv * mlx::kRows - 0.5f, mirror);
                c = lift(pick(l, (t - r.lo) * inv));
            }
            row[i] = c * shade;
        }
    }
}

void draw3D(zc::Canvas& cv, const sensors::Depth* d, const sensors::Thermal* th, const Range& r, int palette,
            bool mirror, const Align& al, const Orbit& o) {
    struct P {
        float x, y, z;
        Col c;
    };
    static std::vector<P> pts;
    pts.clear();
    const Lut& l = lut(palette);
    float inv = 1.0f / std::max(0.1f, r.hi - r.lo);
    float size = 2;
    if (d && d->rows > 0) {
        int step = d->cols > 60 ? 2 : 1;
        float zsum = 0;
        int n = 0;
        uint16_t mn = 65535, mx = 0;
        for (uint16_t z : d->mm)
            if (z) mn = std::min(mn, z), mx = std::max(mx, z);
        for (int j = 0; j < d->rows; j += step)
            for (int i = 0; i < d->cols; i += step) {
                uint16_t z = d->mm[j * d->cols + i];
                if (!z) continue;
                float u = (i + 0.5f) / d->cols, v = (j + 0.5f) / d->rows;
                float zm = z / 1000.0f;
                P p{(u - 0.5f) * 2 * tanf(kDepthHalfH) * zm, (v - 0.5f) * 2 * tanf(kDepthHalfV) * zm, zm, {}};
                float tu, tv;
                if (th && depthToThermal(al, u, v, tu, tv)) {
                    float t = sampleThermal(*th, tu * mlx::kCols - 0.5f, tv * mlx::kRows - 0.5f, mirror);
                    p.c = lift(pick(l, (t - r.lo) * inv));
                } else {
                    p.c = depthColor((z - mn) / std::max(1.0f, (float)(mx - mn)));
                }
                pts.push_back(p);
                zsum += zm;
                n++;
            }
        if (n) {
            float zc_ = zsum / n;
            for (auto& p : pts) p.z -= zc_;
        }
        size = step == 2 ? 2.2f : 3.5f;
    } else if (th) {
        // Terrain: 64 x 48 samples, height = temperature.
        const int gw = 64, gh = 48;
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++) {
                float t = sampleThermal(*th, (i + 0.5f) / gw * mlx::kCols - 0.5f,
                                        (j + 0.5f) / gh * mlx::kRows - 0.5f, mirror);
                float k = std::min(1.0f, std::max(0.0f, (t - r.lo) * inv));
                pts.push_back({(i / (gw - 1.0f) - 0.5f) * 1.6f, (j / (gh - 1.0f) - 0.5f) * 1.2f, -k * 0.6f + 0.3f,
                               pick(l, k)});
            }
        size = 2.4f;
    }
    if (pts.empty()) return;

    // Orbit around the centre; camera on -z looking at +z (the sensor's view).
    float cy = cosf(o.yaw), sy = sinf(o.yaw), cp = cosf(o.pitch), sp = sinf(o.pitch);
    float camD = 2.6f / o.zoom, f = 150;
    static std::vector<float> zbuf;
    zbuf.assign((size_t)zc::W * zc::H, 1e9f);
    int half = (int)(size / 2);
    for (const P& p : pts) {
        float x1 = p.x * cy - p.z * sy, z1 = p.x * sy + p.z * cy;
        float y2 = p.y * cp - z1 * sp, z2 = p.y * sp + z1 * cp;
        float zc2 = z2 + camD;
        if (zc2 < 0.1f) continue;
        float s = f / zc2;
        int px = (int)(zc::W * 0.5f + x1 * s), py = (int)(zc::H * 0.5f + y2 * s);
        // nearer points a touch brighter
        Col c = p.c * std::min(1.2f, std::max(0.55f, 1.45f - zc2 * 0.16f));
        int sz = std::max(1, (int)(size * s / 60 + 0.5f));
        for (int yy = py - half; yy < py - half + sz; yy++) {
            if (yy < 0 || yy >= zc::H) continue;
            for (int xx = px - half; xx < px - half + sz; xx++) {
                if (xx < 0 || xx >= zc::W) continue;
                float& zb = zbuf[(size_t)yy * zc::W + xx];
                if (zc2 < zb) {
                    zb = zc2;
                    cv.row(yy)[xx] = c;
                }
            }
        }
    }
}

}  // namespace view
