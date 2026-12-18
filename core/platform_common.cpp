// Platform pieces shared by the device and the simulator: key labels, the
// ZC_SCRIPT driver, screenshots, state dir.
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <mutex>

#include "platform.h"
#include "platform_impl.h"

namespace zc {

namespace {
const char* const kLabels[kRows][kCols] = {
    {"2", "3", "4", "5", "6", "7", "8", "9", "0", "Del"},
    {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
    {"A", "S", "D", "F", "G", "H", "J", "K", "L", "Enter"},
    {"Ctrl", "Alt", "Z", "X", "C", "V", "B", "N", "M", "Space"},
    {"Esc", "Shift", "Fn", "Sym", "1", "", "", "", "", "Tab"},
};

std::mutex g_shotMu;
std::vector<uint16_t> g_last(W * H);

struct Step {
    double t;
    int key;    // -1 for non-key steps
    int kind;   // 0 tap, 1 down, 2 up, 3 shot, 4 quit
    std::string arg;
};
std::vector<Step> g_script;
size_t g_next = 0;
double g_t0 = 0;
struct Pending {
    double t;
    int key;
};
std::vector<Pending> g_releases;
}  // namespace

double now() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

const char* keyLabel(int k) {
    if (k < 0 || k >= kKeys) return "";
    return kLabels[k / kCols][k % kCols];
}

int keyByLabel(const char* label) {
    for (int k = 0; k < kKeys; k++)
        if (*keyLabel(k) && strcasecmp(keyLabel(k), label) == 0) return k;
    return -1;
}

int digitOf(int k) {
    if (k == K::N1) return 1;
    if (k == K::N0) return 0;
    if (k >= K::N2 && k <= K::N9) return 2 + (k - K::N2);
    return -1;
}

std::string stateDir(const char* name) {
    std::string base;
    const char* x = getenv("XDG_STATE_HOME");
    if (x && *x == '/') base = x;
    else {
        const char* h = getenv("HOME");
        base = std::string(h && *h ? h : "/tmp") + "/.local/state";
    }
    std::string d = base + "/" + name;
    // mkdir -p, one level at a time
    for (size_t i = 1; i <= d.size(); i++)
        if (i == d.size() || d[i] == '/') mkdir(d.substr(0, i).c_str(), 0755);
    return d;
}

bool saveShot(const char* path) {
    std::lock_guard<std::mutex> lock(g_shotMu);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    const int rowBytes = W * 3, pad = (4 - rowBytes % 4) % 4;
    const uint32_t img = (uint32_t)(rowBytes + pad) * H, size = 54 + img;
    uint8_t hdr[54] = {'B', 'M'};
    auto put32 = [&](int at, uint32_t v) { memcpy(hdr + at, &v, 4); };
    put32(2, size);
    put32(10, 54);
    put32(14, 40);
    put32(18, W);
    put32(22, (uint32_t)-H);  // top-down
    hdr[26] = 1;
    hdr[28] = 24;
    put32(34, img);
    fwrite(hdr, 1, 54, f);
    std::vector<uint8_t> row(rowBytes + pad);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint16_t p = g_last[y * W + x];
            uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
            row[x * 3 + 0] = (uint8_t)((b << 3) | (b >> 2));
            row[x * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
            row[x * 3 + 2] = (uint8_t)((r << 3) | (r >> 2));
        }
        fwrite(row.data(), 1, row.size(), f);
    }
    fclose(f);
    return true;
}

namespace impl {

void rememberFrame(const uint16_t* px) {
    std::lock_guard<std::mutex> lock(g_shotMu);
    memcpy(g_last.data(), px, sizeof(uint16_t) * W * H);
}

void loadScript() {
    const char* s = getenv("ZC_SCRIPT");
    g_t0 = now();
    if (!s) return;
    const char* p = s;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        const char* end = p;
        while (*end && *end != ' ' && *end != ',') end++;
        std::string tok(p, end - p);
        p = end;
        size_t colon = tok.find(':');
        if (colon == std::string::npos) continue;
        Step st{atof(tok.substr(0, colon).c_str()), -1, 0, ""};
        std::string a = tok.substr(colon + 1);
        if (a.rfind("shot=", 0) == 0) st.kind = 3, st.arg = a.substr(5);
        else if (a == "quit") st.kind = 4;
        else {
            if (a.size() > 1 && (a.back() == '+' || a.back() == '-')) {
                st.kind = a.back() == '+' ? 1 : 2;
                a.pop_back();
            }
            st.key = keyByLabel(a.c_str());
            if (st.key < 0) {
                fprintf(stderr, "zc: script: unknown key '%s'\n", a.c_str());
                continue;
            }
        }
        g_script.push_back(st);
    }
}

double nextScriptTime() {
    double t = 1e30;
    if (g_next < g_script.size()) t = g_t0 + g_script[g_next].t;
    for (auto& r : g_releases) t = r.t < t ? r.t : t;
    return t;
}

bool runScript(std::vector<KeyEvent>& out) {
    double t = now();
    for (size_t i = 0; i < g_releases.size();) {
        if (g_releases[i].t <= t) {
            out.push_back({g_releases[i].key, false});
            g_releases.erase(g_releases.begin() + i);
        } else i++;
    }
    while (g_next < g_script.size() && g_t0 + g_script[g_next].t <= t) {
        const Step& s = g_script[g_next++];
        switch (s.kind) {
            case 0:
                out.push_back({s.key, true});
                g_releases.push_back({t + 0.08, s.key});
                break;
            case 1: out.push_back({s.key, true}); break;
            case 2: out.push_back({s.key, false}); break;
            case 3:
                if (saveShot(s.arg.c_str())) fprintf(stderr, "zc: shot %s\n", s.arg.c_str());
                else fprintf(stderr, "zc: shot %s failed: %s\n", s.arg.c_str(), strerror(errno));
                break;
            case 4: return false;
        }
    }
    return true;
}

}  // namespace impl
}  // namespace zc
