// Device backend: CP0 panel framebuffer + tca8418 keypad + backlight.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "platform.h"
#include "platform_impl.h"

namespace zc {

namespace {

const char* const kBacklight = "/sys/class/backlight/backlight/brightness";

// Linux keycodes per matrix position with no layer active (overlay keymap).
const uint16_t kBase[kRows][kCols] = {
    {3, 4, 5, 6, 7, 8, 9, 10, 11, 14},
    {16, 17, 18, 19, 20, 21, 22, 23, 24, 25},
    {30, 31, 32, 33, 34, 35, 36, 37, 38, 28},
    {29, 56, 44, 45, 46, 47, 48, 49, 50, 57},
    {1, 42, 0x185, 0x17f, 2, 0, 0, 0, 0, 15},
};

Options g_opt;
int g_fbFd = -1, g_keyFd = -1;
uint8_t* g_fb = nullptr;
size_t g_fbSize = 0, g_stride = 0;
int g_wake[2] = {-1, -1};
std::atomic<bool> g_quit{false};
int g_pendingScan = -1;

// Presenter: the newest frame waits here; the thread copies it into the
// mmapped framebuffer and fsyncs, which pushes it over SPI right away.
std::thread g_presenter;
std::mutex g_pmu;
std::condition_variable g_pcv;
std::vector<uint16_t> g_pending(W * H);
bool g_hasPending = false, g_stop = false;

int g_brightness = 60;  // what we restore to
bool g_screenOn = true;
double g_awakeAt = 0;

int readInt(const char* path, int fallback) {
    FILE* f = fopen(path, "r");
    if (!f) return fallback;
    int v = fallback;
    if (fscanf(f, "%d", &v) != 1) v = fallback;
    fclose(f);
    return v;
}

void writeInt(const char* path, int v) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%d\n", v);
    fclose(f);
}

void onSignal(int) {
    g_quit = true;
    if (g_wake[1] >= 0) {
        char c = 1;
        ssize_t r = write(g_wake[1], &c, 1);
        (void)r;
    }
}

std::string findFb() {
    if (access("/dev/fb_lcd", R_OK | W_OK) == 0) return "/dev/fb_lcd";
    FILE* f = fopen("/proc/fb", "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof line, f)) {
            int n;
            char name[96];
            if (sscanf(line, "%d %95s", &n, name) == 2 && (strstr(name, "mipi") || strstr(name, "st7789"))) {
                fclose(f);
                return "/dev/fb" + std::to_string(n);
            }
        }
        fclose(f);
    }
    return "/dev/fb0";
}

int openKeypad() {
    int fd = ::open("/dev/input/cardputer-zero-internal", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    for (int i = 0; fd < 0 && i < 16; i++) {
        char path[32], name[64] = {};
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int f = ::open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (f < 0) continue;
        if (ioctl(f, EVIOCGNAME(sizeof name - 1), name) >= 0 && strstr(name, "tca8418")) fd = f;
        else ::close(f);
    }
    // Exclusive: APPLaunch keeps its own fd on the keypad and would act on
    // every key we get.
    if (fd >= 0 && g_opt.grabKeys && ioctl(fd, EVIOCGRAB, 1) < 0)
        fprintf(stderr, "%s: EVIOCGRAB: %s\n", g_opt.name, strerror(errno));
    return fd;
}

void presenterLoop() {
    std::vector<uint16_t> frame(W * H);
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(g_pmu);
            g_pcv.wait(lock, [] { return g_hasPending || g_stop; });
            if (g_stop) return;
            frame.swap(g_pending);
            g_hasPending = false;
        }
        for (int y = 0; y < H; y++) memcpy(g_fb + (size_t)y * g_stride, &frame[(size_t)y * W], W * 2);
        fsync(g_fbFd);  // deferred I/O: flush now instead of on its 50 ms timer
    }
}

}  // namespace

bool open(const Options& o, std::string* err) {
    g_opt = o;
    std::string fbPath = findFb();
    g_fbFd = ::open(fbPath.c_str(), O_RDWR | O_CLOEXEC);
    if (g_fbFd < 0) {
        *err = "cannot open " + fbPath;
        return false;
    }
    fb_var_screeninfo v{};
    fb_fix_screeninfo f{};
    if (ioctl(g_fbFd, FBIOGET_VSCREENINFO, &v) < 0 || ioctl(g_fbFd, FBIOGET_FSCREENINFO, &f) < 0) {
        *err = "framebuffer ioctl";
        return false;
    }
    if (v.bits_per_pixel != 16 || (int)v.xres < W || (int)v.yres < H) {
        *err = "framebuffer is not 320x170 RGB565";
        return false;
    }
    g_stride = f.line_length;
    g_fbSize = (size_t)f.line_length * v.yres;
    g_fb = (uint8_t*)mmap(nullptr, g_fbSize, PROT_READ | PROT_WRITE, MAP_SHARED, g_fbFd, 0);
    if (g_fb == MAP_FAILED) {
        g_fb = nullptr;
        *err = "framebuffer mmap";
        return false;
    }
    g_keyFd = openKeypad();
    if (g_keyFd < 0) fprintf(stderr, "%s: no keypad found\n", o.name);
    if (pipe(g_wake) == 0) {
        fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
        fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
    }
    struct sigaction sa {};
    sa.sa_handler = onSignal;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    int b = readInt(kBacklight, -1);
    if (b > 0) g_brightness = b;
    else if (b == 0) writeInt(kBacklight, g_brightness);
    g_screenOn = true;
    g_presenter = std::thread(presenterLoop);
    impl::loadScript();
    return true;
}

void close() {
    {
        std::lock_guard<std::mutex> lock(g_pmu);
        g_stop = true;
    }
    g_pcv.notify_all();
    if (g_presenter.joinable()) g_presenter.join();
    if (!g_screenOn) writeInt(kBacklight, g_brightness);  // leave the launcher a lit screen
    if (g_keyFd >= 0) {
        ioctl(g_keyFd, EVIOCGRAB, 0);
        ::close(g_keyFd);
    }
    if (g_fb) {
        memset(g_fb, 0, g_fbSize);
        munmap(g_fb, g_fbSize);
    }
    if (g_fbFd >= 0) {
        fsync(g_fbFd);
        ::close(g_fbFd);
    }
    g_fb = nullptr;
    g_fbFd = g_keyFd = -1;
}

bool wait(double deadline, std::vector<KeyEvent>& out) {
    if (g_quit) return false;
    double due = deadline;
    double s = impl::nextScriptTime();
    if (s < due) due = s;
    int ms = (int)((due - now()) * 1000.0 + 0.999);
    if (ms < 0) ms = 0;
    if (!out.empty()) ms = 0;
    pollfd fds[2];
    int n = 0;
    fds[n++] = {g_wake[0], POLLIN, 0};
    int keyIdx = -1;
    if (g_keyFd >= 0) keyIdx = n, fds[n++] = {g_keyFd, POLLIN, 0};
    int r = poll(fds, n, ms);
    if (r > 0 && (fds[0].revents & POLLIN)) {
        char buf[16];
        while (read(g_wake[0], buf, sizeof buf) > 0) {
        }
    }
    if (r > 0 && keyIdx >= 0 && (fds[keyIdx].revents & POLLIN)) {
        input_event ev[32];
        ssize_t got;
        while ((got = read(g_keyFd, ev, sizeof ev)) > 0) {
            for (size_t i = 0; i < (size_t)got / sizeof(input_event); i++) {
                const input_event& e = ev[i];
                if (e.type == EV_MSC && e.code == MSC_SCAN) {
                    g_pendingScan = e.value;  // the driver sends it right before its EV_KEY
                } else if (e.type == EV_KEY && e.value != 2) {
                    int scan = g_pendingScan, k = -1;
                    g_pendingScan = -1;
                    if (scan >= 0) {
                        int row = scan >> 4, col = scan & 15;
                        if (row < kRows && col < kCols) k = key(row, col);
                    } else {
                        for (int j = 0; j < kKeys && k < 0; j++)
                            if (kBase[j / kCols][j % kCols] == e.code) k = j;
                    }
                    if (k >= 0) out.push_back({k, e.value == 1});
                }
            }
        }
    }
    if (!impl::runScript(out)) g_quit = true;
    return !g_quit;
}

void wake() {
    if (g_wake[1] >= 0) {
        char c = 'w';
        ssize_t r = write(g_wake[1], &c, 1);
        (void)r;
    }
}

void present(const uint16_t* px) {
    impl::rememberFrame(px);
    {
        std::lock_guard<std::mutex> lock(g_pmu);
        memcpy(g_pending.data(), px, sizeof(uint16_t) * W * H);
        g_hasPending = true;
    }
    g_pcv.notify_one();
}

void setScreen(bool on) {
    if (on == g_screenOn) return;
    g_screenOn = on;
    writeInt(kBacklight, on ? g_brightness : 0);
}

bool screenOn() { return g_screenOn; }

void keepAwake() {
    double t = now();
    if (t - g_awakeAt < 1.0) return;
    g_awakeAt = t;
    if (!g_screenOn) return;
    int b = readInt(kBacklight, -1);
    if (b == 0) {
        writeInt(kBacklight, g_brightness);
        fprintf(stderr, "%s: screen was switched off; back on\n", g_opt.name);
    } else if (b > 0) {
        g_brightness = b;  // follow brightness changes made elsewhere
    }
}

}  // namespace zc
