// Drawing on SDL_Renderer in 1280x720 logical units, scaled uniformly (k) and letterboxed.
#pragma once
#include <SDL3/SDL.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace p2::ui {

constexpr float W = 1280, H = 720;
constexpr float kSkew = 0.17632698f;  // tan(10°): skewX(-10deg) of interactive blocks

struct Col {
  uint8_t r = 0, g = 0, b = 0, a = 255;
};
Col hex(const std::string& s);
Col mix(Col a, Col b, float t);  // t=0 -> a
Col with_a(Col c, float a);       // multiply alpha
inline SDL_FColor fcol(Col c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f}; }

struct V2 {
  float x = 0, y = 0;
};
inline V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
inline V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
inline V2 operator*(V2 a, float s) { return {a.x * s, a.y * s}; }
inline V2 lerp(V2 a, V2 b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
V2 rotate(V2 p, V2 c, float deg);

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct Gfx {
  SDL_Renderer* r = nullptr;
  float k = 1, ox = 0, oy = 0;  // logical -> pixels: p * k + o
  int pw = 0, ph = 0;
  float alpha = 1;  // global multiplier (fades)
  V2 offset{};      // global translation in logical units (slides, shake)

  void begin(SDL_Window* win);
  V2 tp(V2 p) const { return {(p.x + offset.x) * k + ox, (p.y + offset.y) * k + oy}; }
  V2 to_logical(float px, float py) const { return {(px - ox) / k, (py - oy) / k}; }

  void fill_poly(const std::vector<V2>& pts, Col c);                         // convex
  void fill_poly_grad(const std::vector<V2>& pts, const std::vector<Col>& cols);  // per-vertex colours
  void fill_poly_tex(const std::vector<V2>& pts, SDL_Texture* t, float a = 1);   // uv = position / (W,H)
  void rect(float x, float y, float w, float h, Col c);
  void rect_outline(float x, float y, float w, float h, float th, Col c);
  void skew_rect(float x, float y, float w, float h, Col c, float skew = kSkew);  // parallelogram
  void star(float cx, float cy, float size, float rot_deg, Col c, float stretch_y = 1);
  void flame(float cx, float cy, float size, Col c2, Col f1, Col f2, float breathe = 1);
  void ring(float cx, float cy, float rad, float th, float frac, Col c);  // progress ring
  void circle(float cx, float cy, float rad, Col c);
  void stripes(float x, float y, float w, float h, Col a, Col b, float period, float phase);
  void texture(SDL_Texture* t, float x, float y, float w, float h, Col tint, float rot = 0, V2* pivot = nullptr);
  void clip(const Rect& r);
  void unclip();
};

// Deterministic PRNG used by the "destructured" type and irregular outlines (same shape everywhere).
uint32_t str_hash(const std::string& s);
struct Mulberry {
  uint32_t a;
  explicit Mulberry(uint32_t seed) : a(seed) {}
  float next() {
    uint32_t t = a += 0x6D2B79F5u;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return float((t ^ (t >> 14)) >> 0) / 4294967296.0f;
  }
};

// Irregular button outline (UI-SPEC §3): quad with jittered corners + text jitter.
struct Outline {
  V2 c[4];  // tl tr br bl, fractions of the box
  float trot, tx, ty;
};
Outline make_outline(const std::string& seed, bool big);

// Theme background (radial gradient + halftone + ghost name), baked once per theme.
struct Theme;
// art (optional): the game's PIC1 illustration, toned to the theme and faded out before its logo.
SDL_Texture* bake_background(SDL_Renderer* r, const Theme& t, SDL_Surface* art = nullptr, float art_x = 0);

}  // namespace p2::ui
