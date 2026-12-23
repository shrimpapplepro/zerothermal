// Thermal for the CardputerZero: an MLX90640 thermal camera on the Grove port
// and a MaixSense A010 ToF depth camera on USB, seen four ways:
//   1 Thermal   2 Depth   3 Fused (temperature painted on depth)   4 3D cloud
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "font.h"
#include "gfx.h"
#include "platform.h"
#include "sensors.h"
#include "view.h"

using zc::Col;

namespace {

enum View { kThermalView, kDepthView, kFusedView, k3DView, kViews };
const char* const kViewNames[] = {"Thermal", "Depth", "Fused", "3D"};
constexpr double kExitHold = 1.0;

struct Settings {
    int view = kThermalView;
    int palette = view::kIron;
    bool fahrenheit = false;
    bool mirror = true;  // the MLX90640 numbers pixels as seen from the front
    bool moduleScreen = true;  // the A010's own LCD
    view::Align align;
} cfg;

sensors::Thermal g_th;
sensors::Depth g_depth;
bool g_haveTh = false, g_haveDepth = false;
view::Range g_range;
view::Orbit g_orbit;
zc::Canvas g_cv;
double g_now = 0, g_escDown = -1, g_saveAt = -1;
bool g_help = false, g_frozen = false, g_escHint = false, g_dirty = true;
char g_toast[80] = "";
double g_toastAt = 0, g_toastUntil = 0;

// Thermal stats of the current frame
float g_tMin = 0, g_tMax = 0, g_tCenter = 0;
int g_minAt = 0, g_maxAt = 0;
// Depth stats
float g_dCenter = 0, g_dNear = 0, g_dFar = 0;

// ---- settings ------------------------------------------------------------------------------------
std::string settingsPath() { return zc::stateDir("zerothermal") + "/settings"; }

void saveSettings() {
    std::string p = settingsPath(), tmp = p + ".tmp";
    FILE* o = fopen(tmp.c_str(), "w");
    if (!o) return;
    fprintf(o, "view=%d\npalette=%d\nmirror=%d\nfahrenheit=%d\nlens=%d\ndx=%d\ndy=%d\nscreen=%d\n", cfg.view, cfg.palette,
            cfg.mirror ? 1 : 0, cfg.fahrenheit ? 1 : 0,
            cfg.align.lens, (int)lroundf(cfg.align.dx * 1000), (int)lroundf(cfg.align.dy * 1000),
            cfg.moduleScreen ? 1 : 0);
    bool ok = fflush(o) == 0;
    fsync(fileno(o));
    fclose(o);
    if (ok) rename(tmp.c_str(), p.c_str());
    g_saveAt = -1;
}
void saveSoon() { g_saveAt = g_now + 2.0; }

void loadSettings() {
    FILE* in = fopen(settingsPath().c_str(), "r");
    if (!in) return;
    char k[32];
    int v;
    while (fscanf(in, " %31[^=]=%d", k, &v) == 2) {
        if (!strcmp(k, "view")) cfg.view = std::min(std::max(v, 0), kViews - 1);
        else if (!strcmp(k, "palette")) cfg.palette = std::min(std::max(v, 0), view::kPalettes - 1);
        else if (!strcmp(k, "mirror")) cfg.mirror = v != 0;
        else if (!strcmp(k, "fahrenheit")) cfg.fahrenheit = v != 0;
        else if (!strcmp(k, "lens")) cfg.align.lens = v ? 1 : 0;
        else if (!strcmp(k, "screen")) cfg.moduleScreen = v != 0;
        else if (!strcmp(k, "dx")) cfg.align.dx = std::min(std::max(v, -300), 300) / 1000.0f;
        else if (!strcmp(k, "dy")) cfg.align.dy = std::min(std::max(v, -300), 300) / 1000.0f;
    }
    fclose(in);
}

// ---- small ui pieces --------------------------------------------------------------------------------
const Col kBg = zc::hex(0x07090D), kPanel = zc::hex(0x0E121A), kDim = zc::hex(0x7D8AA3), kText = zc::hex(0xE6ECF5),
          kHot = zc::hex(0xFF7A59), kCold = zc::hex(0x6FB6FF), kKey = zc::hex(0xFFD27A);

void toast(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void toast(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_toast, sizeof g_toast, fmt, ap);
    va_end(ap);
    if (g_now > g_toastUntil) g_toastAt = g_now;
    g_toastUntil = g_now + 1.8;
    g_dirty = true;
}

void drawToast(zc::Canvas& cv) {
    if (!g_toast[0] || g_now >= g_toastUntil) return;
    float a = (float)std::min(1.0, std::min((g_now - g_toastAt) / 0.15, (g_toastUntil - g_now) / 0.3));
    float tw = zc::textWidth(g_toast, 11) + 24;
    float x = (zc::W - tw) * 0.5f, y = zc::H - 27 + (1 - a) * 6;
    cv.roundRect(x, y, tw, 19, 9.5f, zc::rgb(3, 5, 9), 0.88f * a);
    cv.roundRectStroke(x + 0.5f, y + 0.5f, tw - 1, 18, 9, 1, zc::hex(0x6A86B8), 0.45f * a);
    zc::text(cv, x + 12, y + 3, g_toast, 11, zc::hex(0xEAF2FF), zc::F_UI, a);
}

// Temperatures are kept in °C everywhere; only what is shown changes.
float shownTemp(float c) { return cfg.fahrenheit ? c * 9 / 5 + 32 : c; }
const char* unitName() { return cfg.fahrenheit ? "°F" : "°C"; }
void fmtTemp(char* b, size_t n, float t) { snprintf(b, n, "%.1f%s", shownTemp(t), unitName()); }
void fmtDist(char* b, size_t n, float mm) {
    if (mm <= 0) snprintf(b, n, "—");
    else if (mm < 1000) snprintf(b, n, "%.0f cm", mm / 10);
    else snprintf(b, n, "%.2f m", mm / 1000);
}

// Label above a big value, in the side panel.
void stat(zc::Canvas& cv, float x, float y, const char* label, const char* value, Col c) {
    zc::text(cv, x, y, label, 9, kDim, zc::F_BOLD);
    zc::text(cv, x, y + 10, value, 17, c, zc::F_BOLD);
}

void colorBar(zc::Canvas& cv, float x, float y, float w, float h, bool depth, const char* lo, const char* hi) {
    for (int i = 0; i < (int)w; i++) {
        float k = i / (w - 1);
        Col c = depth ? view::depthColor(k) : view::thermalColor(cfg.palette, k);
        cv.fillRect(x + i, y, 1, h, c);
    }
    zc::text(cv, x, y + h + 2, lo, 9, kDim, zc::F_MONO);
    zc::textAligned(cv, x + w, y + h + 2, hi, 9, kDim, 2, zc::F_MONO);
}

void marker(zc::Canvas& cv, float x, float y, Col c) {
    cv.ring(x, y, 3.5f, 1.5f, zc::hex(0x000000), 0.7f);
    cv.ring(x, y, 3.0f, 1.2f, c);
}
void crosshair(zc::Canvas& cv, float x, float y) {
    for (int k = 0; k < 2; k++) {
        Col c = k ? zc::hex(0xFFFFFF) : zc::hex(0x000000);
        float wd = k ? 1.0f : 2.4f;
        cv.line(x - 7, y, x - 2.5f, y, wd, c, 0.85f);
        cv.line(x + 2.5f, y, x + 7, y, wd, c, 0.85f);
        cv.line(x, y - 7, x, y - 2.5f, wd, c, 0.85f);
        cv.line(x, y + 2.5f, x, y + 7, wd, c, 0.85f);
    }
}

// A dark box with the sensor's state in it, where its image would be.
void missing(zc::Canvas& cv, float x, float y, float w, float h, const sensors::Status& s, const char* hint) {
    cv.roundRect(x, y, w, h, 6, kPanel);
    cv.roundRectStroke(x + 0.5f, y + 0.5f, w - 1, h - 1, 6, 1, zc::hex(0x2A3446));
    std::string t = s.text.empty() ? "Starting…" : s.text;
    // split "Name: message"
    size_t c = t.find(": ");
    std::string head = c == std::string::npos ? t : t.substr(0, c), body = c == std::string::npos ? "" : t.substr(c + 2);
    zc::textAligned(cv, x + w / 2, y + h / 2 - 22, head.c_str(), 13, kText, 1, zc::F_BOLD);
    zc::textAligned(cv, x + w / 2, y + h / 2 - 3, body.c_str(), 10, s.state == sensors::kError ? kHot : kDim, 1);
    if (hint) zc::textAligned(cv, x + w / 2, y + h / 2 + 13, hint, 9, kDim, 1);
}

// ---- stats ----------------------------------------------------------------------------------------
void thermalStats() {
    g_tMin = 1e9f, g_tMax = -1e9f;
    for (int i = 0; i < mlx::kPixels; i++) {
        float t = g_th.t[i];
        if (t < g_tMin) g_tMin = t, g_minAt = i;
        if (t > g_tMax) g_tMax = t, g_maxAt = i;
    }
    g_tCenter = view::sampleThermal(g_th, (mlx::kCols - 1) / 2.0f, (mlx::kRows - 1) / 2.0f, false);
    g_range.track(g_tMin, g_tMax);
}

void depthStats() {
    std::vector<uint16_t> v;
    v.reserve(g_depth.mm.size());
    for (uint16_t z : g_depth.mm)
        if (z) v.push_back(z);
    if (v.empty()) {
        g_dNear = g_dFar = g_dCenter = 0;
        return;
    }
    // Robust near/far: 2nd and 98th percentiles.
    size_t a = v.size() * 2 / 100, b = v.size() * 98 / 100;
    std::nth_element(v.begin(), v.begin() + a, v.end());
    float nearMm = v[a];
    std::nth_element(v.begin(), v.begin() + b, v.end());
    float farMm = v[b];
    if (g_dFar <= 0) g_dNear = nearMm, g_dFar = farMm;
    g_dNear += (nearMm - g_dNear) * 0.3f;
    g_dFar += (farMm - g_dFar) * 0.3f;
    // Centre: median of the middle 5x5 block.
    std::vector<uint16_t> c;
    int r0 = g_depth.rows / 2 - 2, c0 = g_depth.cols / 2 - 2;
    for (int r = std::max(0, r0); r < std::min(g_depth.rows, r0 + 5); r++)
        for (int k = std::max(0, c0); k < std::min(g_depth.cols, c0 + 5); k++)
            if (uint16_t z = g_depth.mm[r * g_depth.cols + k]) c.push_back(z);
    if (c.empty()) g_dCenter = 0;
    else {
        std::nth_element(c.begin(), c.begin() + c.size() / 2, c.end());
        g_dCenter = c[c.size() / 2];
    }
}

// ---- views ----------------------------------------------------------------------------------------
// Image on the left, panel on the right.
constexpr int kImgX = 6, kPanelX = 210;

void drawThermalView(zc::Canvas& cv) {
    const int w = 192, h = 144, x = kImgX, y = (zc::H - h) / 2;
    char a[24], b[24];
    if (!g_haveTh) {
        missing(cv, x, y, w, h, sensors::thermalStatus(), "MLX90640 on the Grove port");
    } else {
        view::drawThermal(cv, x, y, w, h, g_th, g_range, cfg.palette, cfg.mirror);
        auto at = [&](int px, float& sx, float& sy) {
            int c = px % mlx::kCols, r = px / mlx::kCols;
            if (cfg.mirror) c = mlx::kCols - 1 - c;
            sx = x + (c + 0.5f) * w / mlx::kCols;
            sy = y + (r + 0.5f) * h / mlx::kRows;
        };
        float sx, sy;
        at(g_maxAt, sx, sy);
        marker(cv, sx, sy, kHot);
        at(g_minAt, sx, sy);
        marker(cv, sx, sy, kCold);
        crosshair(cv, x + w / 2.0f, y + h / 2.0f);
    }
    float px = kPanelX;
    fmtTemp(a, sizeof a, g_tMax);
    stat(cv, px, 10, "MAX", g_haveTh ? a : "—", kHot);
    fmtTemp(a, sizeof a, g_tCenter);
    stat(cv, px, 44, "CENTER", g_haveTh ? a : "—", kText);
    fmtTemp(a, sizeof a, g_tMin);
    stat(cv, px, 78, "MIN", g_haveTh ? a : "—", kCold);
    fmtTemp(a, sizeof a, g_range.lo);
    fmtTemp(b, sizeof b, g_range.hi);
    colorBar(cv, px, 118, 102, 7, false, a, b);
    char s[48];
    snprintf(s, sizeof s, "%s%s · %.0f Hz", g_range.locked ? "LOCK" : "AUTO", g_frozen ? " · FROZEN" : "",
             g_haveTh ? g_th.hz : 0.0f);
    zc::text(cv, px, 150, s, 9, g_range.locked || g_frozen ? kKey : kDim, zc::F_BOLD);
}

// The last depth frame stays up while the A010 is away; say that it is old.
bool depthStale() { return g_haveDepth && sensors::depthStatus().state != sensors::kRunning; }

void drawDepthView(zc::Canvas& cv) {
    const int w = 150, h = 150, x = kImgX + 21, y = (zc::H - h) / 2;
    char a[24], b[24];
    if (!g_haveDepth) {
        missing(cv, kImgX, y, 192, h, sensors::depthStatus(), "MaixSense A010, USB (USB-SW: host)");
    } else {
        view::drawDepth(cv, x, y, w, h, g_depth, g_dNear, g_dFar);
        crosshair(cv, x + w / 2.0f, y + h / 2.0f);
    }
    float px = kPanelX;
    fmtDist(a, sizeof a, g_dCenter);
    stat(cv, px, 10, "CENTER", g_haveDepth ? a : "—", kText);
    fmtDist(a, sizeof a, g_dNear);
    stat(cv, px, 44, "NEAREST", g_haveDepth ? a : "—", kHot);
    fmtDist(a, sizeof a, g_dFar);
    stat(cv, px, 78, "FAR", g_haveDepth ? a : "—", kCold);
    fmtDist(a, sizeof a, g_dNear);
    fmtDist(b, sizeof b, g_dFar);
    colorBar(cv, px, 118, 102, 7, true, a, b);
    char s[48];
    if (depthStale()) snprintf(s, sizeof s, "RECONNECTING…");
    else if (g_haveDepth) snprintf(s, sizeof s, "%dx%d · %.0f Hz%s", g_depth.cols, g_depth.rows, g_depth.hz, g_frozen ? " · FROZEN" : "");
    else snprintf(s, sizeof s, "no depth camera");
    zc::text(cv, px, 150, s, 9, g_frozen || depthStale() ? kKey : kDim, zc::F_BOLD);
}

void drawFusedView(zc::Canvas& cv) {
    const int w = 150, h = 150, x = kImgX + 21, y = (zc::H - h) / 2;
    char a[24];
    if (!g_haveDepth) {
        missing(cv, kImgX, y, 192, h, sensors::depthStatus(), "Fused needs the depth camera");
    } else {
        view::drawFused(cv, x, y, w, h, g_depth, g_th, g_haveTh, g_range, cfg.palette, cfg.mirror, cfg.align);
        crosshair(cv, x + w / 2.0f, y + h / 2.0f);
    }
    float px = kPanelX;
    float tc = g_tCenter, tu, tv;
    if (g_haveTh && view::depthToThermal(cfg.align, 0.5f, 0.5f, tu, tv))
        tc = view::sampleThermal(g_th, tu * mlx::kCols - 0.5f, tv * mlx::kRows - 0.5f, cfg.mirror);
    fmtTemp(a, sizeof a, tc);
    stat(cv, px, 10, "CENTER TEMP", g_haveTh ? a : "—", kHot);
    fmtDist(a, sizeof a, g_dCenter);
    stat(cv, px, 44, "DISTANCE", g_haveDepth ? a : "—", kText);
    char s[48];
    snprintf(s, sizeof s, "Lens %s  (V)", view::lensName(cfg.align.lens));
    zc::text(cv, px, 84, s, 10, kText);
    snprintf(s, sizeof s, "Offset %+.0f, %+.0f", cfg.align.dx * 100, cfg.align.dy * 100);
    zc::text(cv, px, 99, s, 10, kDim);
    zc::text(cv, px, 114, "Z C F X  align", 9, kKey, zc::F_MONO);
    zc::text(cv, px, 126, "0  reset", 9, kKey, zc::F_MONO);
    zc::text(cv, px, 150, g_frozen ? "FROZEN" : depthStale() ? "RECONNECTING…" : "", 9, kKey, zc::F_BOLD);
}

void draw3DView(zc::Canvas& cv) {
    if (!g_haveDepth && !g_haveTh) {
        missing(cv, kImgX, 10, zc::W - 2 * kImgX, zc::H - 20, sensors::thermalStatus(), "No sensor to draw");
        return;
    }
    view::draw3D(cv, g_haveDepth ? &g_depth : nullptr, g_haveTh ? &g_th : nullptr, g_range, cfg.palette, cfg.mirror,
                 cfg.align, g_orbit);
    const char* what = g_haveDepth ? (g_haveTh ? "3D · depth + heat" : "3D · depth") : "3D · heat terrain";
    zc::text(cv, 8, 6, what, 11, kText, zc::F_BOLD);
    zc::textAligned(cv, zc::W - 8, 7, g_orbit.manual ? "Enter: spin" : "Z C F X turn · N M zoom", 9, kDim, 2);
}

void drawHelp(zc::Canvas& cv) {
    cv.roundRect(8, 6, zc::W - 16, zc::H - 12, 8, zc::rgb(2, 3, 6), 0.92f);
    cv.roundRectStroke(8.5f, 6.5f, zc::W - 17, zc::H - 13, 8, 1, zc::hex(0x4A5E86), 0.6f);
    zc::text(cv, 18, 12, "Thermal · keys", 13, zc::hex(0xFFFFFF), zc::F_BOLD);
    struct Row {
        const char *k, *v;
    };
    const Row left[] = {{"1-4", "Thermal Depth Fused 3D"}, {"Tab", "Next view"}, {"P", "Colours"},
                        {"L", "Lock range"},            {"Space", "Freeze"},   {"M", "Mirror"},
                        {"U", "°C / °F"},              {"D", "Pause A010 screen"}};
    const Row right[] = {{"S", "Snapshot"},  {"V", "Thermal lens"}, {"ZCFX", "Align / turn"},
                         {"N M", "3D zoom"}, {"0", "Reset align"},  {"H", "Close help"},
                         {"Esc", "Hold to exit"}};
    for (int i = 0; i < 8; i++) {
        float y = 30 + i * 16.5f;
        zc::text(cv, 18, y, left[i].k, 10, kKey, zc::F_MONO);
        zc::text(cv, 58, y, left[i].v, 10, kText);
        if (i == 7) break;
        zc::text(cv, 182, y, right[i].k, 10, kKey, zc::F_MONO);
        zc::text(cv, 222, y, right[i].v, 10, kText);
    }
}

void render() {
    g_cv.clear(kBg);
    switch (cfg.view) {
        case kThermalView: drawThermalView(g_cv); break;
        case kDepthView: drawDepthView(g_cv); break;
        case kFusedView: drawFusedView(g_cv); break;
        default: draw3DView(g_cv); break;
    }
    if (g_help) drawHelp(g_cv);
    else drawToast(g_cv);
}

// ---- snapshot -------------------------------------------------------------------------------------
void snapshot() {
    const char* home = getenv("HOME");
    std::string dir = std::string(home ? home : "/tmp") + "/Pictures";
    mkdir(dir.c_str(), 0755);
    dir += "/Thermal";
    mkdir(dir.c_str(), 0755);
    char stamp[32];
    time_t t = time(nullptr);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    std::string base = dir + "/" + stamp;
    bool ok = zc::saveShot((base + ".bmp").c_str());
    if (ok && g_haveTh) {  // the temperatures too, for later
        FILE* f = fopen((base + (cfg.fahrenheit ? "-thermal-F.csv" : "-thermal-C.csv")).c_str(), "w");
        if (f) {
            for (int r = 0; r < mlx::kRows; r++)
                for (int c = 0; c < mlx::kCols; c++)
                    fprintf(f, "%.2f%c", shownTemp(g_th.t[r * mlx::kCols + c]), c == mlx::kCols - 1 ? '\n' : ',');
            ok = fclose(f) == 0;
        } else ok = false;
    }
    if (ok && g_haveDepth) {
        FILE* f = fopen((base + "-depth.csv").c_str(), "w");
        if (f) {
            for (int r = 0; r < g_depth.rows; r++)
                for (int c = 0; c < g_depth.cols; c++)
                    fprintf(f, "%u%c", g_depth.mm[r * g_depth.cols + c], c == g_depth.cols - 1 ? '\n' : ',');
            ok = fclose(f) == 0;
        } else ok = false;
    }
    fprintf(stderr, "zerothermal: snapshot %s %s\n", base.c_str(), ok ? "saved" : "FAILED");
    if (ok) toast("Saved ~/Pictures/Thermal/%s", stamp);
    else toast("Snapshot failed");
}

// ---- keys -----------------------------------------------------------------------------------------
void setView(int v) {
    cfg.view = (v % kViews + kViews) % kViews;
    toast("%d  %s", cfg.view + 1, kViewNames[cfg.view]);
    saveSoon();
}

void handleKey(int k) {
    using namespace zc::K;
    g_dirty = true;
    if (k == H) {
        g_help = !g_help;
        return;
    }
    int digit = zc::digitOf(k);
    if (digit >= 1 && digit <= kViews) {
        g_help = false;
        setView(digit - 1);
        return;
    }
    bool aligning = cfg.view == kFusedView, turning = cfg.view == k3DView;
    const float step = 0.01f;
    switch (k) {
        case TAB: setView(cfg.view + 1); break;
        case P:
            cfg.palette = (cfg.palette + 1) % view::kPalettes;
            toast("Colours: %s", view::paletteName(cfg.palette));
            saveSoon();
            break;
        case L:
            g_range.locked = !g_range.locked;
            if (g_range.locked) {
                char lo[24], hi[24];
                fmtTemp(lo, sizeof lo, g_range.lo);
                fmtTemp(hi, sizeof hi, g_range.hi);
                toast("Range locked %s – %s", lo, hi);
            } else {
                toast("Range: auto");
            }
            break;
        case SPACE:
            g_frozen = !g_frozen;
            toast(g_frozen ? "Frozen" : "Live");
            break;
        case M:
            if (turning) {
                g_orbit.zoom = std::min(3.0f, g_orbit.zoom * 1.15f);
                g_orbit.manual = true;
                break;
            }
            cfg.mirror = !cfg.mirror;
            toast(cfg.mirror ? "Mirrored" : "Not mirrored");
            saveSoon();
            break;
        case N:
            if (turning) g_orbit.zoom = std::max(0.4f, g_orbit.zoom / 1.15f), g_orbit.manual = true;
            break;
        case zc::K::S: snapshot(); break;
        case U:
            cfg.fahrenheit = !cfg.fahrenheit;
            toast("Temperatures in %s", cfg.fahrenheit ? "Fahrenheit" : "Celsius");
            saveSoon();
            break;
        case D:
            cfg.moduleScreen = !cfg.moduleScreen;
            sensors::setModuleScreen(cfg.moduleScreen);
            toast(cfg.moduleScreen ? "A010 screen live" : "A010 screen paused · faster depth");
            saveSoon();
            break;
        case V:
            cfg.align.lens ^= 1;
            toast("Thermal lens %s", view::lensName(cfg.align.lens));
            saveSoon();
            break;
        case N0:
            if (aligning) {
                cfg.align.dx = cfg.align.dy = 0;
                toast("Alignment reset");
                saveSoon();
            }
            break;
        case ENTER:
            if (turning) {
                g_orbit = view::Orbit{};
                toast("Spin");
            }
            break;
        case LEFT:
        case RIGHT:
        case UP:
        case DOWN: {
            int sx = k == LEFT ? -1 : k == RIGHT ? 1 : 0, sy = k == UP ? -1 : k == DOWN ? 1 : 0;
            if (aligning) {
                cfg.align.dx = std::min(0.3f, std::max(-0.3f, cfg.align.dx + sx * step));
                cfg.align.dy = std::min(0.3f, std::max(-0.3f, cfg.align.dy + sy * step));
                saveSoon();
            } else if (turning) {
                g_orbit.manual = true;
                g_orbit.yaw += sx * 0.15f;
                g_orbit.pitch = std::min(1.4f, std::max(-1.4f, g_orbit.pitch - sy * 0.12f));
            } else if (sx) {
                setView(cfg.view + sx);
            }
            break;
        }
        default: break;
    }
}

void onKey(const zc::KeyEvent& e) {
    using zc::K::ESC;
    if (e.key == ESC) {
        if (e.down) g_escDown = g_now;
        else if (g_escDown >= 0) {
            if (!g_escHint) {
                if (g_help) g_help = false;
                else toast("Hold Esc to exit");
            }
            g_escDown = -1;
            g_escHint = false;
            g_dirty = true;
        }
    }
    if (!e.down) return;
    if (e.key != ESC) handleKey(e.key);
}

}  // namespace

int main() {
    zc::Options opt;
    opt.name = "zerothermal";
    std::string err;
    if (!zc::open(opt, &err)) {
        fprintf(stderr, "zerothermal: %s\n", err.c_str());
        return 1;
    }
    if (!zc::fontInit(&err)) fprintf(stderr, "zerothermal: %s\n", err.c_str());
    zc::flushDenormals();
    fprintf(stderr, "zerothermal: start %s (%s)\n", ZT_VERSION, ZT_GIT);
    g_now = zc::now();
    loadSettings();
    if (const char* v = getenv("ZT_VIEW")) cfg.view = std::min(std::max(atoi(v) - 1, 0), kViews - 1);
    g_cv.resize(zc::W, zc::H);
    sensors::setModuleScreen(cfg.moduleScreen);
    sensors::start();
    toast("%s · H for help", kViewNames[cfg.view]);

    std::vector<uint16_t> fb(zc::W * zc::H);
    std::vector<zc::KeyEvent> evs;
    double lastDraw = 0, spinT = g_now;
    const char* quitWhy = "window closed or signal";
    fprintf(stderr, "zerothermal: ready\n");

    for (;;) {
        evs.clear();
        bool spinning = cfg.view == k3DView && !g_orbit.manual && !g_frozen && (g_haveDepth || g_haveTh);
        bool toasting = g_now < g_toastUntil;
        double wake = g_now + 1.0;
        if (spinning || toasting) wake = std::min(wake, lastDraw + 1.0 / 20);
        if (g_escDown >= 0) wake = std::min(wake, g_escDown + (g_escHint ? kExitHold : 0.3));
        if (g_saveAt > 0) wake = std::min(wake, g_saveAt);
        if (!zc::wait(wake, evs)) break;
        g_now = zc::now();
        for (auto& e : evs) onKey(e);
        if (g_escDown >= 0) {
            double held = g_now - g_escDown;
            if (held >= kExitHold) {
                quitWhy = "Esc held";
                break;
            }
            if (held >= 0.3 && !g_escHint) {
                g_escHint = true;
                toast("Hold Esc to exit");
            }
        }
        if (g_saveAt > 0 && g_now >= g_saveAt) saveSettings();

        if (!g_frozen) {
            if (sensors::thermal(g_th)) {
                g_haveTh = true;
                thermalStats();
                g_dirty = true;
            }
            if (sensors::depth(g_depth)) {
                g_haveDepth = g_depth.rows > 0;
                depthStats();
                g_dirty = true;
            }
        }
        // Sensor status lines change while a sensor is missing.
        static std::string lastStat;
        std::string st = sensors::thermalStatus().text + sensors::depthStatus().text;
        if (st != lastStat) lastStat = st, g_dirty = true;

        if (spinning) {
            g_orbit.yaw = 0.6f * sinf((float)(g_now - spinT) * 0.45f);
            g_dirty = true;
        }
        if (toasting) g_dirty = true;
        zc::keepAwake();
        if (!g_dirty) continue;
        g_dirty = false;
        render();
        g_cv.toRGB565(fb.data());
        zc::present(fb.data());
        lastDraw = g_now;
    }
    fprintf(stderr, "zerothermal: quitting (%s)\n", quitWhy);
    if (g_saveAt > 0) saveSettings();
    sensors::stop();
    zc::close();
    return 0;
}
