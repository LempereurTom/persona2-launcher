#include "ui/text.h"

#include <list>
#include <map>
#include <unordered_map>

#include "util.h"

namespace p2::ui::text {

static SDL_Renderer* g_r = nullptr;
static const char* kSyms[FONT_COUNT] = {"font_anton",      "font_barlow_m", "font_barlow_sb", "font_barlow_b",
                                        "font_barlowc_sb", "font_barlowc_b", "font_dela",      "font_noto",     "font_symbols"};
static std::map<std::pair<int, int>, TTF_Font*> g_fonts;

bool init(SDL_Renderer* r) {
  g_r = r;
  return TTF_Init();
}

static TTF_Font* open(Font f, int px) {
  std::string_view a = p2::asset(kSyms[f]);
  SDL_IOStream* io = SDL_IOFromConstMem(a.data(), a.size());
  TTF_Font* font = TTF_OpenFontIO(io, true, (float)px);
  return font;
}

TTF_Font* raw_font(Font f, int px) {
  px = std::max(4, px);
  auto key = std::make_pair((int)f, px);
  auto it = g_fonts.find(key);
  if (it != g_fonts.end()) return it->second;
  TTF_Font* font = open(f, px);
  if (font && f != NOTO && f != SYMBOLS) {
    if (TTF_Font* fb = raw_font(NOTO, px)) TTF_AddFallbackFont(font, fb);
  }
  if (font && f != SYMBOLS) {  // arrows and face-button shapes, missing from the OFL fonts
    if (TTF_Font* fb = raw_font(SYMBOLS, px)) TTF_AddFallbackFont(font, fb);
  }
  g_fonts[key] = font;
  return font;
}

struct Key {
  int f, px;
  std::string s;
  bool operator==(const Key& o) const { return f == o.f && px == o.px && s == o.s; }
};
struct KeyHash {
  size_t operator()(const Key& k) const { return std::hash<std::string>()(k.s) ^ (k.f * 131 + k.px * 7919); }
};
struct Entry {
  SDL_Texture* t;
  int w, h;
  std::list<Key>::iterator lru;
};
static std::unordered_map<Key, Entry, KeyHash> g_cache;
static std::list<Key> g_lru;

void clear_cache() {
  for (auto& [k, e] : g_cache) SDL_DestroyTexture(e.t);
  g_cache.clear();
  g_lru.clear();
}

void shutdown() {
  clear_cache();
  for (auto& [k, f] : g_fonts)
    if (f) TTF_CloseFont(f);
  g_fonts.clear();
  TTF_Quit();
}

Tex get(Gfx& g, Font f, float size, const std::string& s) {
  Tex out;
  if (s.empty()) return out;
  int px = (int)std::lround(size * g.k);
  Key key{(int)f, px, s};
  auto it = g_cache.find(key);
  if (it == g_cache.end()) {
    TTF_Font* font = raw_font(f, px);
    if (!font) return out;
    SDL_Surface* surf = TTF_RenderText_Blended(font, s.c_str(), s.size(), SDL_Color{255, 255, 255, 255});
    if (!surf) return out;
    SDL_Texture* t = SDL_CreateTextureFromSurface(g_r, surf);
    Entry e{t, surf->w, surf->h, {}};
    SDL_DestroySurface(surf);
    if (!t) return out;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    g_lru.push_front(key);
    e.lru = g_lru.begin();
    it = g_cache.emplace(key, e).first;
    while (g_cache.size() > 900) {
      auto& old = g_lru.back();
      auto oi = g_cache.find(old);
      if (oi != g_cache.end()) {
        SDL_DestroyTexture(oi->second.t);
        g_cache.erase(oi);
      }
      g_lru.pop_back();
    }
  } else {
    g_lru.splice(g_lru.begin(), g_lru, it->second.lru);
  }
  out.t = it->second.t;
  out.w = it->second.w / g.k;
  out.h = it->second.h / g.k;
  return out;
}

float width(Gfx& g, Font f, float size, const std::string& s) {
  if (s.empty()) return 0;
  int px = (int)std::lround(size * g.k);
  TTF_Font* font = raw_font(f, px);
  int w = 0, h = 0;
  if (font) TTF_GetStringSize(font, s.c_str(), s.size(), &w, &h);
  return w / g.k;
}

float draw(Gfx& g, Font f, float size, const std::string& s, float x, float y, Col c, int align, float rot,
           float spacing) {
  if (spacing != 0) {  // letter-spaced: one glyph at a time
    float total = 0;
    std::vector<std::string> chars;
    for (size_t i = 0; i < s.size();) {
      size_t n = 1;
      unsigned char ch = s[i];
      if (ch >= 0xF0) n = 4;
      else if (ch >= 0xE0) n = 3;
      else if (ch >= 0xC0) n = 2;
      chars.push_back(s.substr(i, n));
      i += n;
    }
    for (auto& ch : chars) total += width(g, f, size, ch) + spacing;
    total -= spacing;
    float cx = align == 1 ? x - total / 2 : align == 2 ? x - total : x;
    for (auto& ch : chars) {
      Tex t = get(g, f, size, ch);
      g.texture(t.t, cx, y, t.w, t.h, c);
      cx += width(g, f, size, ch) + spacing;
    }
    return total;
  }
  Tex t = get(g, f, size, s);
  if (!t.t) return 0;
  float dx = align == 1 ? -t.w / 2 : align == 2 ? -t.w : 0;
  g.texture(t.t, x + dx, y, t.w, t.h, c, rot);
  return t.w;
}

float draw_shadow(Gfx& g, Font f, float size, const std::string& s, float x, float y, Col c, Col sh, float dx,
                  float dy, int align) {
  draw(g, f, size, s, x + dx, y + dy, sh, align);
  return draw(g, f, size, s, x, y, c, align);
}

float draw_wrapped(Gfx& g, Font f, float size, const std::string& s, float x, float y, float w, Col c,
                   float line_h, int max_lines) {
  auto words = split(s, ' ');
  std::string line;
  float cy = y;
  int lines = 0;
  for (size_t i = 0; i < words.size(); ++i) {
    std::string cand = line.empty() ? words[i] : line + " " + words[i];
    if (!line.empty() && width(g, f, size, cand) > w) {
      if (++lines >= max_lines) {
        draw(g, f, size, ellipsize(g, f, size, cand, w), x, cy, c);
        return cy - y + line_h;
      }
      draw(g, f, size, line, x, cy, c);
      cy += line_h;
      line = words[i];
    } else {
      line = cand;
    }
  }
  if (!line.empty()) {
    draw(g, f, size, line, x, cy, c);
    cy += line_h;
  }
  return cy - y;
}

std::string ellipsize(Gfx& g, Font f, float size, const std::string& s, float max_w) {
  if (width(g, f, size, s) <= max_w) return s;
  std::string r = s;
  while (!r.empty()) {
    do r.pop_back();
    while (!r.empty() && ((unsigned char)r.back() & 0xC0) == 0x80);
    if (!r.empty() && ((unsigned char)r.back() & 0xC0) == 0xC0) r.pop_back();
    if (width(g, f, size, r + "…") <= max_w) return r + "…";
  }
  return "…";
}

// --- destructured type ----------------------------------------------------------------

struct Glyph {
  std::string ch;
  bool dela;
  float rot, dy, scale;
};
static std::unordered_map<std::string, std::vector<Glyph>> g_dcache;

static const std::vector<Glyph>& layout(const std::string& s) {
  auto it = g_dcache.find(s);
  if (it != g_dcache.end()) return it->second;
  std::vector<Glyph> v;
  Mulberry m(str_hash(s));
  bool first = true;
  for (size_t i = 0; i < s.size();) {
    size_t n = 1;
    unsigned char ch = s[i];
    if (ch >= 0xF0) n = 4;
    else if (ch >= 0xE0) n = 3;
    else if (ch >= 0xC0) n = 2;
    Glyph gl;
    gl.ch = s.substr(i, n);
    float a = m.next(), b = m.next(), c = m.next(), d = m.next();
    gl.rot = (a - .5f) * 13;
    gl.dy = (b - .5f) * 7;
    gl.scale = .93f + c * .16f;
    gl.dela = !first && gl.ch != " " && d < .27f;
    if (first && gl.ch != " ") {
      gl.scale *= 1.14f;
      first = false;
    }
    v.push_back(gl);
    i += n;
  }
  return g_dcache.emplace(s, std::move(v)).first->second;
}

static float glyph_adv(Gfx& g, const Glyph& gl, float size) {
  if (gl.ch == " ") return size * .28f;
  float sz = size * (gl.dela ? .84f : 1.f) * gl.scale;
  return width(g, gl.dela ? DELA : ANTON, sz, gl.ch) * .98f;
}

float dwidth(Gfx& g, const std::string& s, float size) {
  float w = 0;
  for (auto& gl : layout(s)) w += glyph_adv(g, gl, size);
  return w;
}

float ddraw(Gfx& g, const std::string& s, float size, float x, float y, Col c, float focus, int align, Col* shadow,
            V2 so) {
  const auto& gls = layout(s);
  float total = dwidth(g, s, size);
  float cx = align == 1 ? x - total / 2 : align == 2 ? x - total : x;
  float base = y + size * 1.0f;  // baseline-ish: glyph boxes are aligned on their bottom
  for (auto& gl : gls) {
    float adv = glyph_adv(g, gl, size);
    if (gl.ch != " ") {
      float sc = gl.scale + .06f * focus;
      float rot = gl.rot * (1 - 2.6f * focus);
      float dy = gl.dy * (1 - 2.5f * focus);
      float sz = size * (gl.dela ? .84f : 1.f) * sc;
      Font f = gl.dela ? DELA : ANTON;
      Tex t = get(g, f, sz, gl.ch);
      float ty = base - t.h * (gl.dela ? .92f : .97f) + dy;
      if (shadow) g.texture(t.t, cx + so.x, ty + so.y, t.w, t.h, *shadow, rot);
      g.texture(t.t, cx, ty, t.w, t.h, c, rot);
    }
    cx += adv;
  }
  return total;
}

}  // namespace p2::ui::text
