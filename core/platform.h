// zcore: the thin layer between an app and the CardputerZero (or the desktop
// simulator). No LVGL: the app renders every frame itself into a 320x170
// RGB565 buffer and hands it to present().
//
//   Device:    /dev/fb_lcd (panel-mipi-dbi, RGB565) mmapped; frames go out on
//              a presenter thread that fsyncs the fbdev (deferred I/O would
//              otherwise batch them at ~20 fps). Keys from the tca8418 keypad,
//              grabbed exclusively, addressed by matrix position.
//   Simulator: an SDL2 window at 3x; the Mac keyboard stands in for the keypad.
//
// ZC_SCRIPT drives either one without hands, e.g.
//   ZC_SCRIPT="0.5:Tab 1.0:X 1.2:X 2.0:shot=/tmp/a.bmp 2.1:quit"
// Each step is <seconds>:<action>; actions: a key label (press + release),
// Label+ (down) / Label- (up), shot=<path.bmp>, quit.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

namespace zc {

constexpr int W = 320, H = 170;

double now();  // monotonic seconds

// Keys are their place in the CP0 keypad matrix: index = row * 10 + col.
constexpr int kRows = 5, kCols = 10, kKeys = kRows * kCols;
constexpr int key(int r, int c) { return r * kCols + c; }
namespace K {
constexpr int N2 = key(0, 0), N3 = key(0, 1), N4 = key(0, 2), N5 = key(0, 3), N6 = key(0, 4), N7 = key(0, 5),
              N8 = key(0, 6), N9 = key(0, 7), N0 = key(0, 8), DEL = key(0, 9);
constexpr int Q = key(1, 0), W = key(1, 1), E = key(1, 2), R = key(1, 3), T = key(1, 4), Y = key(1, 5), U = key(1, 6),
              I = key(1, 7), O = key(1, 8), P = key(1, 9);
constexpr int A = key(2, 0), S = key(2, 1), D = key(2, 2), F = key(2, 3), G = key(2, 4), H = key(2, 5), J = key(2, 6),
              K_ = key(2, 7), L = key(2, 8), ENTER = key(2, 9);
constexpr int CTRL = key(3, 0), ALT = key(3, 1), Z = key(3, 2), X = key(3, 3), C = key(3, 4), V = key(3, 5),
              B = key(3, 6), N = key(3, 7), M = key(3, 8), SPACE = key(3, 9);
constexpr int ESC = key(4, 0), SHIFT = key(4, 1), FN = key(4, 2), SYM = key(4, 3), N1 = key(4, 4), TAB = key(4, 9);
// The CP0 prints arrows on F Z X C, and outside text entry they act as arrows.
constexpr int UP = F, LEFT = Z, DOWN = X, RIGHT = C;
}  // namespace K

const char* keyLabel(int k);         // "Q", "Enter", "" if none
int keyByLabel(const char* label);   // -1 if unknown (case-insensitive)
int digitOf(int k);                  // 0-9 for the number keys, else -1

struct KeyEvent {
    int key;
    bool down;
};

struct Options {
    const char* name = "app";  // window title, log prefix
    bool grabKeys = true;
};

bool open(const Options& o, std::string* err);
void close();

// Sleep until `deadline` (now() clock) or until a key event arrives. Appends
// events to `out`. Returns false once the app should quit (SIGTERM, SIGINT, the
// simulator window closed, or a script `quit`).
bool wait(double deadline, std::vector<KeyEvent>& out);

// Make a pending wait() return early. Safe from any thread (sensor threads
// call it when a new frame lands).
void wake();

// Show a frame (copied; returns at once on the device).
void present(const uint16_t* rgb565);

// Backlight. setScreen(false) turns it off; a key does not turn it back on by
// itself -- the app decides. keepAwake() restores our brightness if someone
// else (the launcher's idle timer, which cannot see our grabbed keys) turned it
// off while we want it on; call it about once a second.
void setScreen(bool on);
bool screenOn();
void keepAwake();

// Last presented frame as a 24-bit BMP.
bool saveShot(const char* path);

// $XDG_STATE_HOME/<name> or ~/.local/state/<name>, created.
std::string stateDir(const char* name);

}  // namespace zc
