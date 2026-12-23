#include "sensors.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <stdarg.h>
#include <mutex>
#include <thread>

#include "a010.h"
#include "platform.h"

#if ZC_DEVICE
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#endif

namespace sensors {

namespace {

std::mutex g_mu;
std::condition_variable g_cv;
bool g_stop = false, g_active = true;
std::atomic<bool> g_moduleScreen{true};  // the A010's own LCD
Thermal g_thermal;
Depth g_depth;
Status g_tstat, g_dstat;
std::thread g_tthread, g_dthread;

void setStatus(Status& s, State st, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
void setStatus(Status& s, State st, const char* fmt, ...) {
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> l(g_mu);
    if (s.state != st || s.text != buf) {
        if (st == kError || st == kRunning) fprintf(stderr, "zerothermal: %s\n", buf);
        s.state = st;
        s.text = buf;
        zc::wake();
    }
}

// Sleep up to `sec`; false if we should stop. While inactive, waits until active again.
bool nap(double sec) {
    std::unique_lock<std::mutex> l(g_mu);
    g_cv.wait_for(l, std::chrono::duration<double>(sec), [] { return g_stop; });
    while (!g_active && !g_stop) g_cv.wait(l);
    return !g_stop;
}
bool active() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_active && !g_stop;
}
bool fake() {
#if ZC_DEVICE
    const char* f = getenv("ZT_FAKE");
    return f && *f == '1';
#else
    return true;
#endif
}

// Fill dead pixels from their live neighbours.
void patchBroken(const mlx::Params& p, float* t) {
    if (!p.nBroken) return;
    for (int i = 0; i < mlx::kPixels; i++) {
        if (!p.broken[i]) continue;
        int r = i / mlx::kCols, c = i % mlx::kCols;
        float s = 0;
        int n = 0;
        const int d[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (auto& k : d) {
            int rr = r + k[0], cc = c + k[1];
            if (rr < 0 || cc < 0 || rr >= mlx::kRows || cc >= mlx::kCols) continue;
            int j = rr * mlx::kCols + cc;
            if (p.broken[j]) continue;
            s += t[j];
            n++;
        }
        if (n) t[i] = s / n;
    }
}

// ---- fakes (simulator) ---------------------------------------------------------------------------
void fakeThermal() {
    setStatus(g_tstat, kRunning, "Thermal: simulated MLX90640");
    Thermal th;
    double t0 = zc::now();
    while (nap(0.25)) {
        double t = zc::now() - t0;
        float fx = 16 + 7 * sinf((float)t * 0.4f), fy = 11 + 2 * sinf((float)t * 0.7f);
        for (int r = 0; r < mlx::kRows; r++)
            for (int c = 0; c < mlx::kCols; c++) {
                float v = 21.5f + 0.06f * r;  // room, a little warmer towards the floor
                float dx = (c - fx) / 4.5f, dy = (r - fy) / 6.0f;
                float face = expf(-(dx * dx + dy * dy) * 1.6f);
                v += face * 14.5f;
                float mx = (c - 27) / 1.6f, my = (r - 18) / 2.0f;  // a hot mug
                v = std::max(v, 22.0f + 38.0f * expf(-(mx * mx + my * my)));
                v += ((rand() & 255) / 255.0f - 0.5f) * 0.3f;
                th.t[r * mlx::kCols + c] = v;
            }
        th.ta = 29.0f;
        th.hz = 4;
        std::lock_guard<std::mutex> l(g_mu);
        th.seq = g_thermal.seq + 1;
        g_thermal = th;
        zc::wake();
    }
}

void fakeDepth() {
    setStatus(g_dstat, kRunning, "Depth: simulated A010");
    Depth d;
    d.rows = d.cols = 100;
    d.mm.resize(100 * 100);
    double t0 = zc::now();
    while (nap(1.0 / 15)) {
        double t = zc::now() - t0;
        // A room: back wall at 2.4 m, floor below, a ball moving in front, a box on the right.
        float bx = 0.35f * sinf((float)t * 0.6f), by = 0.05f, bz = 1.0f, br = 0.22f;
        for (int r = 0; r < 100; r++)
            for (int c = 0; c < 100; c++) {
                float u = (c - 49.5f) / 49.5f * tanf(35 * (float)M_PI / 180);
                float v = (r - 49.5f) / 49.5f * tanf(30 * (float)M_PI / 180);
                float z = 2.4f;
                if (v > 0.02f) z = std::min(z, 0.55f / v);  // floor 0.55 m below
                // box: x 0.45..0.9, y -0.1..0.55 at z 1.5
                float bxw = u * 1.5f, byw = v * 1.5f;
                if (bxw > 0.45f && bxw < 0.9f && byw > -0.1f && byw < 0.55f) z = std::min(z, 1.5f);
                // ball: ray-sphere
                float dx = u, dy = v, dz = 1, len = sqrtf(dx * dx + dy * dy + 1);
                dx /= len, dy /= len, dz /= len;
                float ox = -bx, oy = -by, oz = -bz;
                float b = ox * dx + oy * dy + oz * dz, cc = ox * ox + oy * oy + oz * oz - br * br;
                float disc = b * b - cc;
                if (disc > 0) {
                    float hit = -b - sqrtf(disc);
                    if (hit > 0) z = std::min(z, hit * dz);
                }
                float n = ((rand() & 255) / 255.0f - 0.5f) * 0.01f;
                d.mm[r * 100 + c] = (uint16_t)std::min(2500.0f, (z + n) * 1000);
            }
        d.hz = 15;
        std::lock_guard<std::mutex> l(g_mu);
        d.seq = g_depth.seq + 1;
        g_depth = d;
        zc::wake();
    }
}

#if ZC_DEVICE
// ---- MLX90640 on the Grove port -----------------------------------------------------------------
constexpr const char* kGrove5v = "/sys/class/leds/grove_5v_out/brightness";
constexpr const char* kGroveFun = "/sys/class/leds/grove_fun/brightness";
constexpr int kAddr = 0x33;

int readInt(const char* p) {
    FILE* f = fopen(p, "r");
    if (!f) return -1;
    int v = -1;
    if (fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
    return v;
}
bool writeInt(const char* p, int v) {
    FILE* f = fopen(p, "w");
    if (!f) return false;
    bool ok = fprintf(f, "%d\n", v) > 0;
    return fclose(f) == 0 && ok;
}

struct Grove {
    int was5v = -1, wasFun = -1;
    bool on = false;
    bool powerUp() {
        if (on) return true;
        if (was5v < 0) was5v = readInt(kGrove5v), wasFun = readInt(kGroveFun);
        on = writeInt(kGrove5v, 1) && writeInt(kGroveFun, 1);
        return on;
    }
    void restore() {
        if (!on) return;
        // Leave it as we found it (the default is off, which saves power).
        if (wasFun >= 0) writeInt(kGroveFun, wasFun);
        if (was5v >= 0) writeInt(kGrove5v, was5v);
        on = false;
    }
};

bool i2cRead(int fd, uint16_t reg, uint16_t* out, int n) {
    // Chunks of <= 128 words, so the keypad (same bus) gets its turn in between.
    while (n > 0) {
        int k = std::min(n, 128);
        uint8_t w[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
        uint8_t r[256];
        i2c_msg m[2] = {{kAddr, 0, 2, w}, {kAddr, I2C_M_RD, (uint16_t)(2 * k), r}};
        i2c_rdwr_ioctl_data d = {m, 2};
        if (ioctl(fd, I2C_RDWR, &d) < 0) return false;
        for (int i = 0; i < k; i++) out[i] = (uint16_t)(r[2 * i] << 8 | r[2 * i + 1]);
        out += k, reg += k, n -= k;
    }
    return true;
}
bool i2cWrite(int fd, uint16_t reg, uint16_t v) {
    uint8_t w[4] = {(uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(v >> 8), (uint8_t)v};
    i2c_msg m = {kAddr, 0, 4, w};
    i2c_rdwr_ioctl_data d = {&m, 1};
    return ioctl(fd, I2C_RDWR, &d) >= 0;
}

void realThermal() {
    static mlx::Params params;  // ~12 KB
    Grove grove;
    std::vector<uint16_t> ee(mlx::kEeWords), frame(mlx::kFrameWords);
    Thermal th;
    for (float& v : th.t) v = 0;
    while (!g_stop) {
        if (!active()) {
            grove.restore();
            if (!nap(0)) break;
            continue;
        }
        setStatus(g_tstat, kSearching, "Thermal: looking on Grove…");
        if (!grove.powerUp()) {
            setStatus(g_tstat, kError, "Thermal: can't power the Grove port");
            if (!nap(3)) break;
            continue;
        }
        if (!nap(0.3)) break;  // let the sensor boot
        int fd = open("/dev/i2c-1", O_RDWR);
        if (fd < 0) {
            setStatus(g_tstat, kError, "Thermal: /dev/i2c-1: %s", strerror(errno));
            if (!nap(3)) break;
            continue;
        }
        uint16_t ctrl = 0;
        if (!i2cRead(fd, 0x2400, ee.data(), mlx::kEeWords) || !mlx::extract(ee.data(), params) ||
            !i2cRead(fd, 0x800D, &ctrl, 1)) {
            close(fd);
            setStatus(g_tstat, kSearching, "Thermal: no MLX90640 on Grove");
            if (!nap(2)) break;
            continue;
        }
        // 4 Hz per subpage, chess pattern, keep the resolution. The control
        // register is RAM, so this does not touch the sensor's EEPROM.
        uint16_t want = (uint16_t)((ctrl & ~0x0380) | (3 << 7) | 0x1000);
        if (want != ctrl) i2cWrite(fd, 0x800D, want);
        i2cWrite(fd, 0x8000, 0x0030);
        fprintf(stderr, "zerothermal: MLX90640 ready, %d dead pixels, ctrl %04x\n", params.nBroken, want);
        setStatus(g_tstat, kRunning, "Thermal: MLX90640");
        double lastFrame = zc::now(), rateT = lastFrame;
        int rateN = 0;
        bool failed = false;
        while (active()) {
            uint16_t st = 0;
            if (!i2cRead(fd, 0x8000, &st, 1)) {
                failed = true;
                break;
            }
            if (!(st & 0x0008)) {
                if (zc::now() - lastFrame > 2.0) {
                    failed = true;
                    break;
                }
                if (!nap(0.02)) break;
                continue;
            }
            if (!i2cRead(fd, 0x0400, frame.data(), mlx::kRamWords) || !i2cRead(fd, 0x800D, &frame[832], 1) ||
                !i2cWrite(fd, 0x8000, 0x0030)) {
                failed = true;
                break;
            }
            frame[833] = st & 1;
            lastFrame = zc::now();
            float ta = mlx::ta(frame.data(), params);
            mlx::temperatures(frame.data(), params, 0.95f, ta - 8, th.t);
            patchBroken(params, th.t);
            th.ta = ta;
            rateN++;
            if (lastFrame - rateT >= 2) {
                th.hz = (float)(rateN / (lastFrame - rateT));
                rateT = lastFrame;
                rateN = 0;
            }
            {
                std::lock_guard<std::mutex> l(g_mu);
                th.seq = g_thermal.seq + 1;
                g_thermal = th;
            }
            zc::wake();
            // The next subpage is ~250 ms away; most of that went into the read.
            if (!nap(0.05)) break;
        }
        close(fd);
        if (failed) {
            setStatus(g_tstat, kSearching, "Thermal: sensor lost, retrying");
            grove.restore();  // power-cycle it
            if (!nap(1)) break;
        }
    }
    grove.restore();
}

// ---- A010 on a serial port -------------------------------------------------------------------------
// USB (the BL702 shows up as an FT2232: ttyUSB*) or the HAT port on the top edge: its back row
// carries 5V OUT (pin 6, switched by ext_5v_out), GND (4), G14 TX (12) and G15 RX (14), which is
// the mini UART, /dev/ttyS0. The HAT's UART only works while its 5V is on (it powers the level
// shifter), so the app switches it on, and back to how it found it when done.
constexpr const char* kHat5v = "/sys/class/leds/ext_5v_out/brightness";
constexpr const char* kHatUart = "/dev/ttyS0";

struct HatPower {
    int was = -1;
    bool on = false;
    bool powerUp() {
        if (on) return true;
        if (was < 0) was = readInt(kHat5v);
        on = writeInt(kHat5v, 1);
        return on;
    }
    void off() {
        writeInt(kHat5v, 0);
        on = false;
    }
    void restore() {
        if (was >= 0) writeInt(kHat5v, was);
        on = false;
    }
};

bool hatAllowed() {
    const char* e = getenv("ZT_A010_HAT");
    if (e && !strcmp(e, "0")) return false;
    return access(kHatUart, R_OK | W_OK) == 0 && access(kHat5v, W_OK) == 0;
}

int baudCode(int b) {
    // AT+BAUD=<code>, from Sipeed's AT command table
    static const int rates[] = {9600, 57600, 115200, 230400, 460800, 921600, 1000000, 2000000, 3000000};
    for (int i = 0; i < 9; i++)
        if (rates[i] == b) return i;
    return -1;
}

std::string findA010Port() {
    if (const char* p = getenv("ZT_A010_PORT")) return p;
    DIR* d = opendir("/dev");
    if (!d) return "";
    std::string best;
    while (dirent* e = readdir(d)) {
        if (!strncmp(e->d_name, "ttyUSB", 6) || !strncmp(e->d_name, "ttyACM", 6)) {
            std::string p = std::string("/dev/") + e->d_name;
            if (best.empty() || p < best) best = p;
        }
    }
    closedir(d);
    return best;
}

speed_t baudConst(int b) {
    switch (b) {
        case 9600: return B9600;
        case 57600: return B57600;
        case 230400: return B230400;
        case 460800: return B460800;
        case 921600: return B921600;
        case 1000000: return B1000000;
        case 2000000: return B2000000;
        case 3000000: return B3000000;
        default: return B115200;
    }
}

int openSerial(const std::string& path, int baud) {
    int fd = open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    termios t{};
    if (tcgetattr(fd, &t) == 0) {
        cfmakeraw(&t);
        cfsetispeed(&t, baudConst(baud));
        cfsetospeed(&t, baudConst(baud));
        t.c_cflag |= CLOCAL | CREAD;
        tcsetattr(fd, TCSANOW, &t);
    }
    tcflush(fd, TCIOFLUSH);
    return fd;
}

void sendAt(int fd, const char* cmd) {
    std::string s = std::string(cmd) + "\r";
    ssize_t r = write(fd, s.data(), s.size());
    (void)r;
    tcdrain(fd);
    usleep(80 * 1000);  // the module wants a moment between commands
}

// Reads for up to `secs`; true once a whole, checksummed frame came through.
bool waitFrame(int fd, double secs) {
    a010::Parser p;
    a010::Frame f;
    uint8_t buf[2048];
    double until = zc::now() + secs;
    while (!g_stop && zc::now() < until) {
        pollfd pf = {fd, POLLIN, 0};
        if (poll(&pf, 1, 100) > 0) {
            ssize_t n = read(fd, buf, sizeof buf);
            if (n > 0) p.feed(buf, (size_t)n);
            if (p.next(f)) return true;
        }
    }
    return false;
}

// The A010 on the HAT UART: power it, find the baud it talks at, move it to `want`.
// Returns an open fd at `baud`, or -1. The module streams to the UART on its own after
// power-up; Sipeed's docs don't say whether a baud set with AT+BAUD survives a power cycle,
// so try `want` first and then the 115200 default.
int openHatA010(HatPower& hat, int want, int& baud) {
    hat.off();  // a known state: a fresh boot
    if (!nap(0.3)) return -1;
    if (!hat.powerUp()) return -1;
    if (!nap(2.0)) return -1;  // it boots and starts its ISP (1-2 s)
    int tries[2] = {want, 115200};
    for (int i = 0; i < 2; i++) {
        int b = tries[i];
        if (i == 1 && b == want) break;
        int fd = openSerial(kHatUart, b);
        if (fd < 0) return -1;
        sendAt(fd, "AT+DISP=5");  // garbage to it if this is the wrong baud, which is harmless
        sendAt(fd, "AT+ISP=1");
        if (!waitFrame(fd, 2.5)) {
            close(fd);
            continue;
        }
        if (b == want) {
            baud = b;
            return fd;
        }
        // Found at b: switch it to `want` and check it followed.
        int code = baudCode(want);
        if (code >= 0) {
            char cmd[32];
            snprintf(cmd, sizeof cmd, "AT+BAUD=%d", code);
            sendAt(fd, cmd);
            close(fd);
            int fd2 = openSerial(kHatUart, want);
            if (fd2 >= 0) {
                sendAt(fd2, "AT+DISP=5");
                if (waitFrame(fd2, 2.5)) {
                    baud = want;
                    return fd2;
                }
                close(fd2);
            }
            // It didn't take: start over at the default and stay there.
            fprintf(stderr, "zerothermal: A010 did not come up at %d baud, using %d\n", want, b);
            hat.off();
            if (!nap(0.3) || !hat.powerUp() || !nap(2.0)) return -1;
            fd = openSerial(kHatUart, b);
            if (fd < 0) return -1;
            sendAt(fd, "AT+DISP=5");
            sendAt(fd, "AT+ISP=1");
            if (!waitFrame(fd, 2.5)) {
                close(fd);
                return -1;
            }
        }
        baud = b;
        return fd;
    }
    return -1;
}

void realDepth() {
    a010::Parser parser;
    a010::Frame fr;
    Depth d;
    HatPower hat;
    // 921600 is a clean divisor of the 400 MHz core clock that drives the mini UART (0.5% off);
    // 1000000 and 2000000 are exact. Override with ZT_A010_BAUD.
    int hatWant = 921600;
    if (const char* b = getenv("ZT_A010_BAUD")) hatWant = atoi(b);
    double hatRetry = 0;
    // Ask the module something every so often: people report its USB stream stalls less that way.
    double pingEvery = 1.0;
    if (const char* v = getenv("ZT_A010_PING")) pingEvery = atof(v);  // seconds, 0 = never
    bool screen = true;   // what the module was last told
    bool resume = false;  // reopening after a USB stall: it is still set up and streaming
    int stalls = 0;
    while (!g_stop) {
        if (!active()) {
            resume = false;
            hat.restore();
            if (!nap(0)) break;
            continue;
        }
        std::string port = findA010Port();
        if (port.empty()) resume = false;
        bool viaHat = false;
        int baud = 115200;
        int fd = -1;
        if (!port.empty()) {
            hat.restore();
            if (const char* b = getenv("ZT_A010_BAUD")) baud = atoi(b);
            fd = openSerial(port, baud);
            if (fd < 0) {
                setStatus(g_dstat, kError, "Depth: %s: %s", port.c_str(), strerror(errno));
                if (!nap(3)) break;
                continue;
            }
        } else if (hatAllowed() && zc::now() >= hatRetry) {
            setStatus(g_dstat, kSearching, "Depth: looking on the HAT port…");
            fd = openHatA010(hat, hatWant, baud);
            if (fd < 0) {
                hat.restore();
                hatRetry = zc::now() + 10;  // nothing there; don't keep cycling the port's power
                setStatus(g_dstat, kSearching, "Depth: plug in the A010 (USB or HAT)");
                if (!nap(2)) break;
                continue;
            }
            viaHat = true;
            port = kHatUart;
        } else {
            setStatus(g_dstat, kSearching, "Depth: plug in the A010 (USB or HAT)");
            if (!nap(2)) break;
            continue;
        }
        bool uart = viaHat || (getenv("ZT_A010_PORT") != nullptr && port.find("ttyUSB") == std::string::npos &&
                               port.find("ttyACM") == std::string::npos);
        // Stream to USB (or UART), with the module's own screen running or paused (its light stays
        // on). Drawing on it halves the frame rate: ~10 Hz with the screen, ~20 Hz without.
        auto disp = [uart](bool on) {
            return uart ? (on ? "AT+DISP=5" : "AT+DISP=4") : (on ? "AT+DISP=3" : "AT+DISP=2");
        };
        if (!resume) {
            setStatus(g_dstat, kSearching, "Depth: starting A010 on %s", port.c_str() + 5);
            if (uart) fprintf(stderr, "zerothermal: A010 on %s at %d baud\n", port.c_str(), baud);
            screen = g_moduleScreen;
            sendAt(fd, disp(screen));
            sendAt(fd, "AT+UNIT=0");
            // A frame is ~rows*cols+22 bytes, 10 bits each on the wire. USB takes the full 100x100;
            // a UART gets the finest binning that fits 15 fps: 100x100 needs ~1.5 Mbaud, 50x50 ~380k.
            sendAt(fd, !uart || baud >= 2000000 ? "AT+BINN=1" : baud >= 460800 ? "AT+BINN=2" : "AT+BINN=4");
            sendAt(fd, "AT+FPS=15");
            sendAt(fd, "AT+ISP=1");
        }
        parser = a010::Parser();
        const double opened = zc::now();
        double lastFrame = opened, rateT = opened, kicked = opened, pinged = opened;
        int rateN = 0;
        uint8_t buf[4096];
        bool lost = false, stalled = false;
        while (active()) {
            if (screen != g_moduleScreen) {
                screen = g_moduleScreen;
                sendAt(fd, disp(screen));
            }
            pollfd p = {fd, POLLIN, 0};
            int r = poll(&p, 1, 100);
            if (r < 0 && errno != EINTR) {
                lost = true;
                break;
            }
            if (r > 0) {
                if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
                    lost = true;
                    break;
                }
                ssize_t n = read(fd, buf, sizeof buf);
                if (n < 0 && errno != EAGAIN) {
                    lost = true;
                    break;
                }
                if (n > 0) parser.feed(buf, (size_t)n);
            }
            double now = zc::now();
            if (!uart && pingEvery > 0 && now - pinged >= pingEvery) {
                pinged = now;
                ssize_t w = write(fd, "AT+ISP?\r", 8);
                (void)w;
            }
            if (parser.next(fr)) {
                d.rows = fr.rows;
                d.cols = fr.cols;
                d.mm.resize(fr.px.size());
                for (size_t i = 0; i < fr.px.size(); i++)
                    d.mm[i] = a010::valid(fr.px[i]) ? (uint16_t)a010::mm(fr.px[i]) : 0;
                lastFrame = now;
                rateN++;
                if (now - rateT >= 2) {
                    d.hz = (float)(rateN / (now - rateT));
                    rateT = now;
                    rateN = 0;
                }
                {
                    std::lock_guard<std::mutex> l(g_mu);
                    d.seq = g_depth.seq + 1;
                    g_depth = d;
                }
                setStatus(g_dstat, kRunning, viaHat ? "Depth: A010 %dx%d (HAT)" : "Depth: A010 %dx%d", d.cols,
                          d.rows);
                zc::wake();
            } else if (!viaHat && now - lastFrame > (lastFrame > opened ? 0.5 : resume ? 1.5 : 6.0)) {
                // The module now and then stalls its USB endpoint ("urb stopped: -32" in the kernel
                // log). Linux then stops reading the port until it is opened again, so do that.
                stalled = true;
                resume = lastFrame > opened;  // else reopening alone didn't do it: set it up again
                break;
            } else if (now - lastFrame > 3 && now - kicked > 3) {
                // Nothing streaming: ask again (it may have been set to LCD only).
                kicked = now;
                setStatus(g_dstat, kSearching, "Depth: no frames from %s", port.c_str() + 5);
                sendAt(fd, disp(screen));
                sendAt(fd, "AT+ISP=1");
                if (viaHat && now - lastFrame > 10) lost = true;  // power-cycle and renegotiate
                if (lost) break;
            }
        }
        if (!lost && !active()) {
            // Leaving: stop the module's infrared light and its streaming, or it runs on and drains
            // the battery. (The Cardputer's USB 5 V is always on, so its screen light stays lit.)
            sendAt(fd, "AT+ISP=0");
            sendAt(fd, "AT+DISP=0");
        }
        close(fd);
        if (stalled) {
            fprintf(stderr, "zerothermal: A010 USB stall %d, reopening %s%s\n", ++stalls, port.c_str(),
                    resume ? "" : " and setting it up again");
            if (!resume) setStatus(g_dstat, kSearching, "Depth: reconnecting to the A010");
        } else {
            resume = false;
        }
        if (lost) {
            setStatus(g_dstat, kSearching, "Depth: A010 disconnected");
            if (!nap(1)) break;
        }
    }
    hat.restore();
}
#endif

void thermalMain() {
#if ZC_DEVICE
    if (!fake()) return realThermal();
#endif
    fakeThermal();
}
void depthMain() {
#if ZC_DEVICE
    if (!fake()) return realDepth();
#endif
    fakeDepth();
}

}  // namespace

void start() {
    g_stop = false;
    g_tthread = std::thread(thermalMain);
    g_dthread = std::thread(depthMain);
}

void stop() {
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_stop = true;
    }
    g_cv.notify_all();
    if (g_tthread.joinable()) g_tthread.join();
    if (g_dthread.joinable()) g_dthread.join();
}

void setModuleScreen(bool on) { g_moduleScreen = on; }

void setActive(bool on) {
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_active = on;
    }
    g_cv.notify_all();
}

bool thermal(Thermal& have) {
    std::lock_guard<std::mutex> l(g_mu);
    if (g_thermal.seq == have.seq) return false;
    have = g_thermal;
    return true;
}
bool depth(Depth& have) {
    std::lock_guard<std::mutex> l(g_mu);
    if (g_depth.seq == have.seq) return false;
    have = g_depth;
    return true;
}
Status thermalStatus() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_tstat;
}
Status depthStatus() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_dstat;
}

}  // namespace sensors
