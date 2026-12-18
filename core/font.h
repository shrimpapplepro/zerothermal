// Anti-aliased text from the system's TrueType fonts (stb_truetype), glyphs
// cached per size. Device fonts: Nunito Sans (UI), DejaVu Sans Condensed Bold
// (headings), DejaVu Sans Mono (numbers); the simulator finds copies in
// third_party/fonts.
#pragma once
#include <string>

#include "gfx.h"

namespace zc {

enum FontFace { F_UI, F_BOLD, F_MONO, kFaces };

bool fontInit(std::string* err);

// Draw UTF-8 text with its top-left at (x, y); returns the advance width.
float text(Canvas& cv, float x, float y, const char* s, float size, Col c, FontFace f = F_UI, float a = 1);
float textWidth(const char* s, float size, FontFace f = F_UI);
// Align: 0 left, 1 centre, 2 right of x.
float textAligned(Canvas& cv, float x, float y, const char* s, float size, Col c, int align, FontFace f = F_UI,
                  float a = 1);

}  // namespace zc
