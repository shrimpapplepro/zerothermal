// Simulator backend: the 320x170 screen in an SDL window at 3x. The Mac
// keyboard stands in for the keypad with the same labels; the Mac arrow keys
// are F Z X C (the CP0's arrows), Backspace is Del. F12 saves /tmp/<name>.bmp.
#include <SDL.h>
#include <atomic>
#include <stdio.h>
#include <string.h>

#include "platform.h"
#include "platform_impl.h"

namespace zc {

namespace {
constexpr int kScale = 3;
Options g_opt;
SDL_Window* g_win = nullptr;
SDL_Renderer* g_ren = nullptr;
SDL_Texture* g_tex = nullptr;
bool g_quit = false, g_screen = true;
std::atomic<bool> g_woken{false};
std::vector<uint16_t> g_frame(W * H);

int keyFor(SDL_Keycode k) {
    switch (k) {
        case SDLK_BACKSPACE: return K::DEL;
        case SDLK_RETURN: return K::ENTER;
        case SDLK_SPACE: return K::SPACE;
        case SDLK_ESCAPE: return K::ESC;
        case SDLK_TAB: return K::TAB;
        case SDLK_LCTRL: return K::CTRL;
        case SDLK_LALT: return K::ALT;
        case SDLK_LSHIFT: return K::SHIFT;
        case SDLK_UP: return K::UP;
        case SDLK_DOWN: return K::DOWN;
        case SDLK_LEFT: return K::LEFT;
        case SDLK_RIGHT: return K::RIGHT;
        default: break;
    }
    if ((k >= SDLK_a && k <= SDLK_z) || (k >= SDLK_0 && k <= SDLK_9)) {
        char one[2] = {(char)k, 0};
        return keyByLabel(one);
    }
    return -1;
}

void blit() {
    if (!g_screen) {
        static std::vector<uint16_t> black(W * H, 0);
        SDL_UpdateTexture(g_tex, nullptr, black.data(), W * 2);
    } else {
        SDL_UpdateTexture(g_tex, nullptr, g_frame.data(), W * 2);
    }
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, nullptr, nullptr);
    SDL_RenderPresent(g_ren);
}
}  // namespace

bool open(const Options& o, std::string* err) {
    g_opt = o;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        *err = SDL_GetError();
        return false;
    }
    bool hidden = getenv("ZC_SCRIPT") && getenv("ZC_HIDDEN");
    g_win = SDL_CreateWindow(o.name, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * kScale, H * kScale,
                             hidden ? SDL_WINDOW_HIDDEN : 0);
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED);
    if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_SOFTWARE);
    g_tex = g_ren ? SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, W, H) : nullptr;
    if (!g_win || !g_ren || !g_tex) {
        *err = SDL_GetError();
        return false;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    impl::loadScript();
    return true;
}

void close() {
    if (g_tex) SDL_DestroyTexture(g_tex);
    if (g_ren) SDL_DestroyRenderer(g_ren);
    if (g_win) SDL_DestroyWindow(g_win);
    SDL_Quit();
}

bool wait(double deadline, std::vector<KeyEvent>& out) {
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) g_quit = true;
            if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_F12 && e.type == SDL_KEYDOWN) {
                    std::string p = std::string("/tmp/") + g_opt.name + ".bmp";
                    saveShot(p.c_str());
                    fprintf(stderr, "saved %s\n", p.c_str());
                    continue;
                }
                int k = keyFor(e.key.keysym.sym);
                if (k >= 0) out.push_back({k, e.type == SDL_KEYDOWN});
            }
            if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_EXPOSED) blit();
        }
        if (!impl::runScript(out)) g_quit = true;
        if (g_quit) return false;
        if (!out.empty() || g_woken.exchange(false)) return true;
        double t = now(), due = deadline, s = impl::nextScriptTime();
        if (s < due) due = s;
        if (t >= due) return true;
        int ms = (int)((due - t) * 1000.0);
        SDL_WaitEventTimeout(nullptr, ms > 10 ? 10 : (ms < 1 ? 1 : ms));
    }
}

void wake() { g_woken = true; }

void present(const uint16_t* px) {
    impl::rememberFrame(px);
    memcpy(g_frame.data(), px, sizeof(uint16_t) * W * H);
    blit();
}

void setScreen(bool on) {
    g_screen = on;
    blit();
}
bool screenOn() { return g_screen; }
void keepAwake() {}

}  // namespace zc
