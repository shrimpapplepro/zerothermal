// Sipeed MaixSense A010 ToF depth camera (100x100, 8-bit) over its USB virtual
// serial port or its 4-pin UART. Frame format from the Sipeed wiki:
//   00 FF | len u16 LE (bytes after it, up to the last pixel) | 16 info bytes
//   (rows at [14], cols at [15], frame id u16 LE at [16]) | rows*cols pixels |
//   checksum (sum of all bytes before it & 0xFF) | tail 0xDD (0xCC also seen)
// Pixel p at UNIT=0 means (p / 5.1)^2 mm.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace a010 {

struct Frame {
    int rows = 0, cols = 0;
    uint16_t id = 0;
    std::vector<uint8_t> px;
};

// Feed bytes as they arrive; pops whole, checked frames.
class Parser {
public:
    void feed(const uint8_t* d, size_t n);
    bool next(Frame& out);
    unsigned badFrames = 0;

private:
    std::vector<uint8_t> buf_;
    std::vector<Frame> ready_;
};

// Distance in mm of a raw pixel at UNIT=0. 0 and 255 are treated as no data.
inline float mm(uint8_t p) { return (p / 5.1f) * (p / 5.1f); }
inline bool valid(uint8_t p) { return p != 0 && p != 255; }

}  // namespace a010
