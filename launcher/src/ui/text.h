// Text: embedded OFL fonts, cached textures per (font, pixel size, string), destructured type.
#pragma once
#include <SDL3_ttf/SDL_ttf.h>

#include <string>

#include "ui/gfx.h"

namespace p2::ui::text {

enum Font { ANTON, BARLOW_M, BARLOW_SB, BARLOW_B, BC_SB, BC_B, DELA, NOTO, SYMBOLS, FONT_COUNT };

bool init(SDL_Renderer* r);
void shutdown();
void clear_cache();  // on scale or language change
TTF_Font* raw_font(Font f, int px);

struct Tex {
  SDL_Texture* t = nullptr;
  float w = 0, h = 0;  // logical units
};
Tex get(Gfx& g, Font f, float size, const std::string& s);
float width(Gfx& g, Font f, float size, const std::string& s);

// align: 0 left, 1 center, 2 right. y = top of the line box. Returns the logical width.
float draw(Gfx& g, Font f, float size, const std::string& s, float x, float y, Col c, int align = 0,
           float rot = 0, float spacing = 0);
float draw_shadow(Gfx& g, Font f, float size, const std::string& s, float x, float y, Col c, Col sh, float dx,
                  float dy, int align = 0);
// Wraps on spaces; returns the height used.
float draw_wrapped(Gfx& g, Font f, float size, const std::string& s, float x, float y, float w, Col c,
                   float line_h, int max_lines = 99);
std::string ellipsize(Gfx& g, Font f, float size, const std::string& s, float max_w);

// Destructured type (UI-SPEC §2): per-letter rotation/offset/scale, ~27 % letters in Dela Gothic.
// focus 0..1 animates the "reshuffle". Returns the logical width.
float dwidth(Gfx& g, const std::string& s, float size);
float ddraw(Gfx& g, const std::string& s, float size, float x, float y, Col c, float focus = 0, int align = 0,
            Col* shadow = nullptr, V2 shadow_off = {});

}  // namespace p2::ui::text
