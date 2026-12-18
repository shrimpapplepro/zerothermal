// MLX90640 32x24 thermal sensor: calibration maths after Melexis' reference
// driver (MLX90640_API.c, Apache-2.0), rewritten. Pure functions on words that
// the I/O layer read from the chip, so they can be tested off the device.
#pragma once
#include <stdint.h>

namespace mlx {

constexpr int kCols = 32, kRows = 24, kPixels = kCols * kRows;
constexpr int kEeWords = 832;    // 0x2400..0x273F
constexpr int kRamWords = 832;   // 0x0400..0x073F
// A frame as the driver hands it on: RAM words, then the control register
// (0x800D) at [832] and the subpage (status & 1) at [833].
constexpr int kFrameWords = kRamWords + 2;

struct Params {
    int16_t kVdd, vdd25;
    float KvPTAT, KtPTAT, alphaPTAT;
    int16_t vPTAT25;
    int16_t gainEE;
    float tgc, KsTa;
    uint8_t resolutionEE, calibrationModeEE;
    float ksTo[5];
    int16_t ct[5];
    float alpha[kPixels];  // real alpha (already corrected for the TGC)
    int16_t offset[kPixels];
    float kta[kPixels], kv[kPixels];
    float cpAlpha[2];
    int16_t cpOffset[2];
    float cpKta, cpKv;
    float ilChessC[3];
    bool broken[kPixels];  // offset word 0 (dead) or flagged outlier
    int nBroken;
};

// false if the EEPROM looks blank or corrupt.
bool extract(const uint16_t* ee, Params& p);

float vdd(const uint16_t* frame, const Params& p);
float ta(const uint16_t* frame, const Params& p);

// Fills `to` (°C) for the pixels of this frame's subpage; the others are left
// as they were, so feeding both subpages in turn keeps a full image.
// emissivity ~0.95 for skin and most matte things; tr = reflected temperature
// (Melexis: ta - 8 in open air).
void temperatures(const uint16_t* frame, const Params& p, float emissivity, float tr, float* to);

// Which subpage a pixel belongs to in chess mode.
inline int chessSubpage(int pixel) { return ((pixel / 32) ^ pixel) & 1; }

}  // namespace mlx
