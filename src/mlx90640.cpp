#include "mlx90640.h"

#include <math.h>

namespace mlx {

namespace {
inline int sgn(int v, int bits) { return v >= (1 << (bits - 1)) ? v - (1 << bits) : v; }
}  // namespace

bool extract(const uint16_t* ee, Params& p) {
    int blank = 0;
    for (int i = 0; i < kEeWords; i++) blank += ee[i] == 0 || ee[i] == 0xFFFF;
    if (blank > kEeWords / 2) return false;

    // Vdd
    p.kVdd = (int16_t)(sgn((ee[51] & 0xFF00) >> 8, 8) * 32);
    p.vdd25 = (int16_t)((((ee[51] & 0x00FF) - 256) << 5) - 8192);
    // PTAT
    p.KvPTAT = sgn((ee[50] & 0xFC00) >> 10, 6) / 4096.0f;
    p.KtPTAT = sgn(ee[50] & 0x03FF, 10) / 8.0f;
    p.vPTAT25 = (int16_t)ee[49];
    p.alphaPTAT = ((ee[16] & 0xF000) >> 12) / 4.0f + 8.0f;
    p.gainEE = (int16_t)ee[48];
    p.tgc = sgn(ee[60] & 0x00FF, 8) / 32.0f;
    p.resolutionEE = (uint8_t)((ee[56] & 0x3000) >> 12);
    p.KsTa = sgn((ee[60] & 0xFF00) >> 8, 8) / 8192.0f;

    // KsTo and the corner temperatures of the four ranges
    int step = ((ee[63] & 0x3000) >> 12) * 10;
    p.ct[0] = -40;
    p.ct[1] = 0;
    p.ct[2] = (int16_t)(((ee[63] & 0x00F0) >> 4) * step);
    p.ct[3] = (int16_t)(p.ct[2] + ((ee[63] & 0x0F00) >> 8) * step);
    p.ct[4] = 400;
    float ksToScale = (float)(1 << ((ee[63] & 0x000F) + 8));
    p.ksTo[0] = sgn(ee[61] & 0x00FF, 8) / ksToScale;
    p.ksTo[1] = sgn((ee[61] & 0xFF00) >> 8, 8) / ksToScale;
    p.ksTo[2] = sgn(ee[62] & 0x00FF, 8) / ksToScale;
    p.ksTo[3] = sgn((ee[62] & 0xFF00) >> 8, 8) / ksToScale;
    p.ksTo[4] = -0.0002f;

    // Compensation pixels
    float cpAlphaScale = (float)(1ULL << (((ee[32] & 0xF000) >> 12) + 27));
    p.cpOffset[0] = (int16_t)sgn(ee[58] & 0x03FF, 10);
    p.cpOffset[1] = (int16_t)(sgn((ee[58] & 0xFC00) >> 10, 6) + p.cpOffset[0]);
    p.cpAlpha[0] = sgn(ee[57] & 0x03FF, 10) / cpAlphaScale;
    p.cpAlpha[1] = (1.0f + sgn((ee[57] & 0xFC00) >> 10, 6) / 128.0f) * p.cpAlpha[0];
    int ktaScale1 = ((ee[56] & 0x00F0) >> 4) + 8, ktaScale2 = ee[56] & 0x000F;
    int kvScale = (ee[56] & 0x0F00) >> 8;
    p.cpKta = sgn(ee[59] & 0x00FF, 8) / (float)(1 << ktaScale1);
    p.cpKv = sgn((ee[59] & 0xFF00) >> 8, 8) / (float)(1 << kvScale);

    // Interleave/chess correction (used only when the chip runs in the other mode)
    p.calibrationModeEE = (uint8_t)(((ee[10] & 0x0800) >> 4) ^ 0x80);
    p.ilChessC[0] = sgn(ee[53] & 0x003F, 6) / 16.0f;
    p.ilChessC[1] = sgn((ee[53] & 0x07C0) >> 6, 5) / 2.0f;
    p.ilChessC[2] = sgn((ee[53] & 0xF800) >> 11, 5) / 8.0f;

    // Per-pixel alpha
    int accRemScale = ee[32] & 0x000F, accColumnScale = (ee[32] & 0x00F0) >> 4,
        accRowScale = (ee[32] & 0x0F00) >> 8;
    double alphaScale = (double)(1ULL << (((ee[32] & 0xF000) >> 12) + 30));
    int alphaRef = ee[33];
    int accRow[24], accCol[32];
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 4; k++) accRow[i * 4 + k] = sgn((ee[34 + i] >> (4 * k)) & 0xF, 4);
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 4; k++) accCol[i * 4 + k] = sgn((ee[40 + i] >> (4 * k)) & 0xF, 4);

    // Per-pixel offset
    int occRemScale = ee[16] & 0x000F, occColumnScale = (ee[16] & 0x00F0) >> 4,
        occRowScale = (ee[16] & 0x0F00) >> 8;
    int offsetRef = (int16_t)ee[17];
    int occRow[24], occCol[32];
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 4; k++) occRow[i * 4 + k] = sgn((ee[18 + i] >> (4 * k)) & 0xF, 4);
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 4; k++) occCol[i * 4 + k] = sgn((ee[24 + i] >> (4 * k)) & 0xF, 4);

    // Kta / Kv by row/column parity: index 2 * (row & 1) + (col & 1)
    float ktaRC[4] = {(float)sgn((ee[54] & 0xFF00) >> 8, 8), (float)sgn((ee[55] & 0xFF00) >> 8, 8),
                      (float)sgn(ee[54] & 0x00FF, 8), (float)sgn(ee[55] & 0x00FF, 8)};
    float kvRC[4] = {(float)sgn((ee[52] & 0xF000) >> 12, 4), (float)sgn((ee[52] & 0x00F0) >> 4, 4),
                     (float)sgn((ee[52] & 0x0F00) >> 8, 4), (float)sgn(ee[52] & 0x000F, 4)};

    p.nBroken = 0;
    for (int i = 0; i < kRows; i++) {
        for (int j = 0; j < kCols; j++) {
            int px = i * kCols + j;
            uint16_t w = ee[64 + px];
            int a = sgn((w & 0x03F0) >> 4, 6) * (1 << accRemScale);
            a = alphaRef + (accRow[i] << accRowScale) + (accCol[j] << accColumnScale) + a;
            p.alpha[px] = (float)(a / alphaScale) - p.tgc * (p.cpAlpha[0] + p.cpAlpha[1]) / 2;

            int o = sgn((w & 0xFC00) >> 10, 6) * (1 << occRemScale);
            p.offset[px] = (int16_t)(offsetRef + (occRow[i] << occRowScale) + (occCol[j] << occColumnScale) + o);

            int split = 2 * (i & 1) + (j & 1);
            float k = (float)(sgn((w & 0x000E) >> 1, 3) * (1 << ktaScale2));
            p.kta[px] = (ktaRC[split] + k) / (float)(1 << ktaScale1);
            p.kv[px] = kvRC[split] / (float)(1 << kvScale);

            p.broken[px] = w == 0 || (w & 1);
            p.nBroken += p.broken[px];
        }
    }
    return true;
}

float vdd(const uint16_t* f, const Params& p) {
    float v = (int16_t)f[810];
    int resRAM = (f[832] & 0x0C00) >> 10;
    float corr = (float)(1 << p.resolutionEE) / (float)(1 << resRAM);
    return (corr * v - p.vdd25) / p.kVdd + 3.3f;
}

float ta(const uint16_t* f, const Params& p) {
    float dv = vdd(f, p) - 3.3f;
    float ptat = (int16_t)f[800];
    float ptatArt = (int16_t)f[768];
    ptatArt = ptat / (ptat * p.alphaPTAT + ptatArt) * 262144.0f;
    return (ptatArt / (1 + p.KvPTAT * dv) - p.vPTAT25) / p.KtPTAT + 25;
}

void temperatures(const uint16_t* f, const Params& p, float emissivity, float tr, float* to) {
    int subPage = f[833] & 1;
    float v = vdd(f, p), dv = v - 3.3f;
    float t = ta(f, p), dt = t - 25;
    float ta4 = powf(t + 273.15f, 4), tr4 = powf(tr + 273.15f, 4);
    float taTr = tr4 - (tr4 - ta4) / emissivity;

    float alphaCorrR[4];
    alphaCorrR[0] = 1 / (1 + p.ksTo[0] * 40);
    alphaCorrR[1] = 1;
    alphaCorrR[2] = 1 + p.ksTo[1] * p.ct[2];
    alphaCorrR[3] = alphaCorrR[2] * (1 + p.ksTo[2] * (p.ct[3] - p.ct[2]));

    float gain = (float)p.gainEE / (float)(int16_t)f[778];
    int mode = (f[832] & 0x1000) >> 5;

    float cp[2];
    cp[0] = (int16_t)f[776] * gain;
    cp[1] = (int16_t)f[808] * gain;
    float cpComp = (1 + p.cpKta * dt) * (1 + p.cpKv * dv);
    cp[0] -= p.cpOffset[0] * cpComp;
    if (mode == p.calibrationModeEE) cp[1] -= p.cpOffset[1] * cpComp;
    else cp[1] -= (p.cpOffset[1] + p.ilChessC[0]) * cpComp;

    for (int px = 0; px < kPixels; px++) {
        int il = (px / 32) & 1;
        int chess = il ^ (px & 1);
        int pattern = mode == 0 ? il : chess;
        if (pattern != subPage) continue;
        int conv = ((px + 2) / 4 - (px + 3) / 4 + (px + 1) / 4 - px / 4) * (1 - 2 * il);

        float ir = (int16_t)f[px] * gain;
        ir -= p.offset[px] * (1 + p.kta[px] * dt) * (1 + p.kv[px] * dv);
        if (mode != p.calibrationModeEE) ir += p.ilChessC[2] * (2 * il - 1) - p.ilChessC[1] * conv;
        ir -= p.tgc * cp[subPage];
        ir /= emissivity;

        float a = p.alpha[px] * (1 + p.KsTa * dt);
        float sx = a * a * a * (ir + a * taTr);
        sx = sqrtf(sqrtf(sx)) * p.ksTo[1];
        float x = ir / (a * (1 - p.ksTo[1] * 273.15f) + sx) + taTr;
        float o = x > 0 ? sqrtf(sqrtf(x)) - 273.15f : -273.15f;
        int r = o < p.ct[1] ? 0 : o < p.ct[2] ? 1 : o < p.ct[3] ? 2 : 3;
        x = ir / (a * alphaCorrR[r] * (1 + p.ksTo[r] * (o - p.ct[r]))) + taTr;
        to[px] = x > 0 ? sqrtf(sqrtf(x)) - 273.15f : -273.15f;
    }
}

}  // namespace mlx
