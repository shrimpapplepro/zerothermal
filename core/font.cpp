#include "font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <unordered_map>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"

namespace zc {

namespace {

struct Face {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    bool ok = false;
};
Face g_faces[kFaces];
Face g_fallback;  // DejaVu Sans: symbols the UI font lacks (arrows, bullets)

struct Glyph {
    int x0 = 0, y0 = 0, w = 0, h = 0;  // bitmap box relative to the pen on the baseline
    float adv = 0;
    std::vector<uint8_t> a;
};
std::unordered_map<uint64_t, Glyph> g_cache;

bool loadFile(const std::string& path, std::vector<unsigned char>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? n : 0);
    bool ok = n > 0 && fread(out.data(), 1, n, f) == (size_t)n;
    fclose(f);
    return ok;
}

bool loadFace(Face& face, const std::vector<std::string>& names) {
    std::vector<std::string> dirs;
    if (const char* d = getenv("ZC_FONT_DIR")) dirs.push_back(d);
    dirs.push_back("/usr/share/fonts/truetype/nunito-sans");
    dirs.push_back("/usr/share/fonts/truetype/dejavu");
#ifdef ZC_SIM_FONT_DIR
    dirs.push_back(ZC_SIM_FONT_DIR);
#endif
    for (auto& n : names)
        for (auto& d : dirs) {
            if (!loadFile(d + "/" + n, face.data)) continue;
            if (stbtt_InitFont(&face.info, face.data.data(), stbtt_GetFontOffsetForIndex(face.data.data(), 0))) {
                face.ok = true;
                return true;
            }
        }
    return false;
}

uint32_t nextCp(const char*& s) {
    const unsigned char* u = (const unsigned char*)s;
    uint32_t c = *u;
    int n = 0;
    if (c < 0x80) n = 0;
    else if ((c & 0xE0) == 0xC0) c &= 0x1F, n = 1;
    else if ((c & 0xF0) == 0xE0) c &= 0x0F, n = 2;
    else if ((c & 0xF8) == 0xF0) c &= 0x07, n = 3;
    else c = '?';
    s++;
    for (int i = 0; i < n && (*s & 0xC0) == 0x80; i++) c = (c << 6) | (*s++ & 0x3F);
    return c;
}

const Glyph& glyph(FontFace f, float size, uint32_t cp) {
    int q = (int)lroundf(size * 4);
    uint64_t k = ((uint64_t)f << 56) | ((uint64_t)q << 32) | cp;
    auto it = g_cache.find(k);
    if (it != g_cache.end()) return it->second;
    Glyph& g = g_cache[k];
    Face* face = &g_faces[f];
    if (!face->ok || !stbtt_FindGlyphIndex(&face->info, (int)cp)) {
        if (g_fallback.ok && stbtt_FindGlyphIndex(&g_fallback.info, (int)cp)) face = &g_fallback;
    }
    if (!face->ok) return g;
    // Same pixel size across faces: scale by the em so the fallback matches.
    float scale = stbtt_ScaleForMappingEmToPixels(&face->info, size);
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&face->info, (int)cp, &adv, &lsb);
    g.adv = adv * scale;
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&face->info, (int)cp, scale, scale, &x0, &y0, &x1, &y1);
    g.x0 = x0, g.y0 = y0, g.w = x1 - x0, g.h = y1 - y0;
    if (g.w > 0 && g.h > 0) {
        g.a.resize((size_t)g.w * g.h);
        stbtt_MakeCodepointBitmap(&face->info, g.a.data(), g.w, g.h, g.w, scale, scale, (int)cp);
    }
    return g;
}

float ascent(FontFace f, float size) {
    Face& face = g_faces[f].ok ? g_faces[f] : g_fallback;
    if (!face.ok) return size;
    int a, d, l;
    stbtt_GetFontVMetrics(&face.info, &a, &d, &l);
    return a * stbtt_ScaleForMappingEmToPixels(&face.info, size);
}

}  // namespace

bool fontInit(std::string* err) {
    loadFace(g_faces[F_UI], {"NunitoSans-VariableFont_YTLC,opsz,wdth,wght.ttf", "DejaVuSans.ttf"});
    loadFace(g_faces[F_BOLD], {"DejaVuSansCondensed-Bold.ttf", "DejaVuSans-Bold.ttf"});
    loadFace(g_faces[F_MONO], {"DejaVuSansMono.ttf"});
    loadFace(g_fallback, {"DejaVuSans.ttf", "DejaVuSansCondensed-Bold.ttf"});
    if (!g_faces[F_UI].ok && !g_faces[F_BOLD].ok && !g_fallback.ok) {
        *err = "no fonts found";
        return false;
    }
    return true;
}

float textWidth(const char* s, float size, FontFace f) {
    float w = 0;
    while (*s) w += glyph(f, size, nextCp(s)).adv;
    return w;
}

float text(Canvas& cv, float x, float y, const char* s, float size, Col c, FontFace f, float a) {
    float base = roundf(y + ascent(f, size));
    float pen = x;
    while (*s) {
        const Glyph& g = glyph(f, size, nextCp(s));
        int gx = (int)lroundf(pen) + g.x0, gy = (int)base + g.y0;
        for (int j = 0; j < g.h; j++) {
            int py = gy + j;
            if (py < cv.cy0 || py >= cv.cy1) continue;
            const uint8_t* src = &g.a[(size_t)j * g.w];
            for (int i = 0; i < g.w; i++) {
                if (!src[i]) continue;
                // a touch of gamma so small light-on-dark text does not look thin
                float k = powf(src[i] / 255.0f, 0.8f) * a;
                cv.blend(gx + i, py, c, k);
            }
        }
        pen += g.adv;
    }
    return pen - x;
}

float textAligned(Canvas& cv, float x, float y, const char* s, float size, Col c, int align, FontFace f, float a) {
    float w = textWidth(s, size, f);
    if (align == 1) x -= w * 0.5f;
    else if (align == 2) x -= w;
    return text(cv, x, y, s, size, c, f, a);
}

}  // namespace zc
