// Drawing: colour maps, the thermal and depth images, the fused overlay and
// the 3D point cloud. Everything draws into a zc::Canvas.
#pragma once
#include "gfx.h"
#include "sensors.h"

namespace view {

enum Palette { kIron, kRainbow, kWhiteHot, kBlackHot, kPalettes };
const char* paletteName(int p);
zc::Col thermalColor(int palette, float k);  // k in 0..1
zc::Col depthColor(float k);                  // 0 near (warm) .. 1 far (cool)

// Bilinear temperature at a point in sensor pixels (0..31, 0..23).
float sampleThermal(const sensors::Thermal& th, float x, float y, bool mirror);

struct Range {
    float lo = 20, hi = 30;
    bool locked = false;
    void track(float mn, float mx);  // eases towards the frame's range unless locked
};

// Image rectangles
void drawThermal(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Thermal& th, const Range& r,
                 int palette, bool mirror);
void drawDepth(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Depth& d, float nearMm, float farMm);

// Lens geometry for lining thermal up with depth.
struct Align {
    int lens = 0;           // 0: 110x75 (wide MLX90640 BAA), 1: 55x35 (BAB)
    float dx = 0, dy = 0;   // offset in thermal-image fractions
};
const char* lensName(int lens);
// Depth-image point (u, v in 0..1) -> thermal-image point (0..1); false if outside.
bool depthToThermal(const Align& a, float u, float v, float& tu, float& tv);

void drawFused(zc::Canvas& cv, int x, int y, int w, int h, const sensors::Depth& d, const sensors::Thermal& th,
               bool haveThermal, const Range& r, int palette, bool mirror, const Align& al);

struct Orbit {
    float yaw = 0, pitch = 0.35f, zoom = 1;
    bool manual = false;
};
// Point cloud from depth (coloured by temperature when available), or the
// thermal image as a terrain when there is no depth.
void draw3D(zc::Canvas& cv, const sensors::Depth* d, const sensors::Thermal* th, const Range& r, int palette,
            bool mirror, const Align& al, const Orbit& o);

}  // namespace view
