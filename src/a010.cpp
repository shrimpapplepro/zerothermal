#include "a010.h"

#include <string.h>

namespace a010 {

void Parser::feed(const uint8_t* d, size_t n) {
    buf_.insert(buf_.end(), d, d + n);
    for (;;) {
        // Find the header.
        size_t i = 0;
        while (i + 1 < buf_.size() && !(buf_[i] == 0x00 && buf_[i + 1] == 0xFF)) i++;
        if (i) buf_.erase(buf_.begin(), buf_.begin() + i);
        if (buf_.size() < 4) break;
        size_t len = buf_[2] | (buf_[3] << 8);
        if (len < 16 || len > 16 + 100 * 100) {  // not a real header; skip it
            buf_.erase(buf_.begin(), buf_.begin() + 2);
            badFrames++;
            continue;
        }
        size_t total = 4 + len + 2;
        if (buf_.size() < total) break;
        const uint8_t* f = buf_.data();
        int rows = f[14], cols = f[15];
        unsigned sum = 0;
        for (size_t k = 0; k < total - 2; k++) sum += f[k];
        uint8_t tail = f[total - 1];
        bool ok = (tail == 0xDD || tail == 0xCC) && (sum & 0xFF) == f[total - 2] &&
                  (size_t)rows * cols == len - 16 && rows > 0 && cols > 0;
        if (!ok) {
            badFrames++;
            buf_.erase(buf_.begin(), buf_.begin() + 2);
            continue;
        }
        Frame fr;
        fr.rows = rows;
        fr.cols = cols;
        fr.id = (uint16_t)(f[16] | (f[17] << 8));
        fr.px.assign(f + 20, f + 20 + rows * cols);
        if (ready_.size() > 2) ready_.erase(ready_.begin());  // keep only the newest
        ready_.push_back(std::move(fr));
        buf_.erase(buf_.begin(), buf_.begin() + total);
    }
    if (buf_.size() > 64 * 1024) buf_.clear();
}

bool Parser::next(Frame& out) {
    if (ready_.empty()) return false;
    out = std::move(ready_.back());
    ready_.clear();
    return true;
}

}  // namespace a010
