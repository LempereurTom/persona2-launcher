#include "ui/gfx.h"

#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>

#include "ui/text.h"
#include "ui/theme.h"

namespace p2::ui {

static int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return 0;
}

Col hex(const std::string& s) {
  Col c;
  if (s.size() < 7 || s[0] != '#') return c;
  c.r = uint8_t(hexv(s[1]) * 16 + hexv(s[2]));
  c.g = uint8_t(hexv(s[3]) * 16 + hexv(s[4]));
  c.b = uint8_t(hexv(s[5]) * 16 + hexv(s[6]));
  if (s.size() >= 9) c.a = uint8_t(hexv(s[7]) * 16 + hexv(s[8]));
  return c;
}

Col mix(Col a, Col b, float t) {
  auto m = [&](uint8_t x, uint8_t y) { return uint8_t(std::clamp(x + (y - x) * t, 0.f, 255.f)); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

Col with_a(Col c, float a) {
  c.a = uint8_t(std::clamp(c.a * a, 0.f, 255.f));
  return c;
}

V2 rotate(V2 p, V2 c, float deg) {
  float r = deg * 3.14159265f / 180.f, s = std::sin(r), co = std::cos(r);
  V2 d = p - c;
  return {c.x + d.x * co - d.y * s, c.y + d.x * s + d.y * co};
}

void Gfx::begin(SDL_Window* win) {
  SDL_GetRenderOutputSize(r, &pw, &ph);
  k = std::min(pw / W, ph / H);
  ox = (pw - W * k) / 2;
  oy = (ph - H * k) / 2;
  alpha = 1;
  offset = {};
}

void Gfx::fill_poly(const std::vector<V2>& pts, Col c) {
  if (pts.size() < 3) return;
  std::vector<SDL_Vertex> v(pts.size());
  SDL_FColor fc = fcol(with_a(c, alpha));
  for (size_t i = 0; i < pts.size(); ++i) {
    V2 p = tp(pts[i]);
    v[i] = {{p.x, p.y}, fc, {0, 0}};
  }
  std::vector<int> idx;
  for (size_t i = 1; i + 1 < pts.size(); ++i) idx.insert(idx.end(), {0, (int)i, (int)i + 1});
  SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::fill_poly_grad(const std::vector<V2>& pts, const std::vector<Col>& cols) {
  if (pts.size() < 3) return;
  std::vector<SDL_Vertex> v(pts.size());
  for (size_t i = 0; i < pts.size(); ++i) {
    V2 p = tp(pts[i]);
    v[i] = {{p.x, p.y}, fcol(with_a(cols[i % cols.size()], alpha)), {0, 0}};
  }
  std::vector<int> idx;
  for (size_t i = 1; i + 1 < pts.size(); ++i) idx.insert(idx.end(), {0, (int)i, (int)i + 1});
  SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::fill_poly_tex(const std::vector<V2>& pts, SDL_Texture* t, float a) {
  if (pts.size() < 3 || !t) return;
  std::vector<SDL_Vertex> v(pts.size());
  SDL_FColor fc{1, 1, 1, a * alpha};
  for (size_t i = 0; i < pts.size(); ++i) {
    V2 p = tp(pts[i]);
    v[i] = {{p.x, p.y}, fc, {std::clamp(pts[i].x / W, 0.f, 1.f), std::clamp(pts[i].y / H, 0.f, 1.f)}};
  }
  std::vector<int> idx;
  for (size_t i = 1; i + 1 < pts.size(); ++i) idx.insert(idx.end(), {0, (int)i, (int)i + 1});
  SDL_RenderGeometry(r, t, v.data(), (int)v.size(), idx.data(), (int)idx.size());
}

void Gfx::rect(float x, float y, float w, float h, Col c) { fill_poly({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, c); }

void Gfx::rect_outline(float x, float y, float w, float h, float th, Col c) {
  rect(x, y, w, th, c);
  rect(x, y + h - th, w, th, c);
  rect(x, y, th, h, c);
  rect(x + w - th, y, th, h, c);
}

void Gfx::skew_rect(float x, float y, float w, float h, Col c, float skew) {
  float d = h * skew / 2;
  fill_poly({{x + d, y}, {x + w + d, y}, {x + w - d, y + h}, {x - d, y + h}}, c);
}

// 4-point star: M0-50 C3-8 8-3 50 0 ... sampled once.
static const std::vector<V2>& star_shape() {
  static std::vector<V2> pts;
  if (!pts.empty()) return pts;
  auto bez = [](V2 a, V2 b, V2 c, V2 d, float t) {
    float u = 1 - t;
    return a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t);
  };
  V2 tips[4] = {{0, -50}, {50, 0}, {0, 50}, {-50, 0}};
  for (int q = 0; q < 4; ++q) {
    V2 a = tips[q], d = tips[(q + 1) % 4];
    // control points: rotate (3,-8),(8,-3) by q*90°
    V2 c1{3, -8}, c2{8, -3};
    for (int i = 0; i < q; ++i) {
      c1 = {-c1.y, c1.x};
      c2 = {-c2.y, c2.x};
    }
    for (int i = 0; i < 8; ++i) pts.push_back(bez(a, c1, c2, d, i / 8.f));
  }
  return pts;
}

void Gfx::star(float cx, float cy, float size, float rot, Col c, float sy) {
  const auto& s = star_shape();
  std::vector<V2> pts;
  pts.reserve(s.size() + 1);
  pts.push_back({cx, cy});
  float sc = size / 100.f;
  for (auto& p : s) pts.push_back(rotate({cx + p.x * sc, cy + p.y * sc * sy}, {cx, cy}, rot));
  pts.push_back(pts[1]);
  fill_poly(pts, c);
}

void Gfx::flame(float cx, float cy, float size, Col c2, Col f1, Col f2, float breathe) {
  float sy = 2.0f * breathe;
  star(cx, cy, size, 0, c2, sy);
  star(cx, cy, size * .72f, 0, f1, sy);
  star(cx, cy, size * .46f, 0, f2, sy);
  star(cx, cy, size * .22f, 0, {255, 255, 255, 255}, sy);
}

void Gfx::circle(float cx, float cy, float rad, Col c) {
  std::vector<V2> pts;
  int n = 28;
  for (int i = 0; i < n; ++i) {
    float a = i * 6.2831853f / n;
    pts.push_back({cx + std::cos(a) * rad, cy + std::sin(a) * rad});
  }
  fill_poly(pts, c);
}

void Gfx::ring(float cx, float cy, float rad, float th, float frac, Col c) {
  int n = std::max(2, (int)(48 * frac));
  for (int i = 0; i < n; ++i) {
    float a0 = -1.5707963f + frac * 6.2831853f * i / n, a1 = -1.5707963f + frac * 6.2831853f * (i + 1) / n;
    fill_poly({{cx + std::cos(a0) * rad, cy + std::sin(a0) * rad},
               {cx + std::cos(a1) * rad, cy + std::sin(a1) * rad},
               {cx + std::cos(a1) * (rad - th), cy + std::sin(a1) * (rad - th)},
               {cx + std::cos(a0) * (rad - th), cy + std::sin(a0) * (rad - th)}},
              c);
  }
}

void Gfx::stripes(float x, float y, float w, float h, Col a, Col b, float period, float phase) {
  clip({x, y, w, h});
  rect(x, y, w, h, a);
  float half = period / 2;
  for (float s = x - h - period + std::fmod(phase, period); s < x + w + h; s += period)
    fill_poly({{s, y + h}, {s + half, y + h}, {s + half + h, y}, {s + h, y}}, b);
  unclip();
}

void Gfx::texture(SDL_Texture* t, float x, float y, float w, float h, Col tint, float rot, V2* pivot) {
  if (!t) return;
  SDL_SetTextureColorMod(t, tint.r, tint.g, tint.b);
  SDL_SetTextureAlphaModFloat(t, tint.a / 255.f * alpha);
  V2 p = tp({x, y});
  SDL_FRect dst{p.x, p.y, w * k, h * k};
  if (rot == 0) {
    SDL_RenderTexture(r, t, nullptr, &dst);
  } else {
    SDL_FPoint c = pivot ? SDL_FPoint{pivot->x * k, pivot->y * k} : SDL_FPoint{dst.w / 2, dst.h / 2};
    SDL_RenderTextureRotated(r, t, nullptr, &dst, rot, &c, SDL_FLIP_NONE);
  }
}

void Gfx::clip(const Rect& rc) {
  V2 a = tp({rc.x, rc.y});
  SDL_Rect cr{(int)std::floor(a.x), (int)std::floor(a.y), (int)std::ceil(rc.w * k), (int)std::ceil(rc.h * k)};
  SDL_SetRenderClipRect(r, &cr);
}
void Gfx::unclip() { SDL_SetRenderClipRect(r, nullptr); }

uint32_t str_hash(const std::string& s) {
  uint32_t h = 0;
  for (unsigned char c : s) h = h * 31 + c;
  return h;
}

Outline make_outline(const std::string& seed, bool big) {
  Mulberry m(str_hash(seed));
  Outline o;
  float lx = big ? .03f : .04f, ly = big ? .09f : .16f;
  o.c[0] = {m.next() * lx, m.next() * ly};
  o.c[1] = {1 - m.next() * .04f, m.next() * .08f};
  o.c[2] = {1 - m.next() * .04f, .84f + m.next() * .16f};
  o.c[3] = {m.next() * lx, .84f + m.next() * .16f};
  o.trot = big ? -3.2f + m.next() * 4.4f : -2.4f + m.next() * 4.8f;
  o.tx = -3 + m.next() * 8;
  o.ty = -2 + m.next() * 4;
  return o;
}

SDL_Texture* bake_background(SDL_Renderer* r, const Theme& t) {
  const int w = 1280, h = 720;
  SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  auto* px = (uint8_t*)s->pixels;
  float cx = w * .40f, cy = h * .46f;
  float rx = std::max(cx, w - cx) * 1.4142f, ry = std::max(cy, h - cy) * 1.4142f;
  Col stop1 = mix(t.cd, t.c, .62f);
  // dot mask direction: 118deg
  float ang = (118 - 90) * 3.14159265f / 180.f, dx = std::cos(ang), dy = std::sin(ang);
  float pmin = 0, pmax = w * dx + h * dy;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float d = std::sqrt(((x - cx) / rx) * ((x - cx) / rx) + ((y - cy) / ry) * ((y - cy) / ry));
      Col c;
      if (d < .26f) c = mix(t.cd, stop1, d / .26f);
      else if (d < .58f) c = mix(stop1, t.c, (d - .26f) / .32f);
      else c = mix(t.c, t.c2, std::min(1.f, (d - .58f) / .42f));
      // halftone dots (r 1.3, pitch 10, black 20%), visible near opposite corners only
      float fx = std::fmod((float)x, 10.f) - 5, fy = std::fmod((float)y, 10.f) - 5;
      float dd = std::sqrt(fx * fx + fy * fy);
      if (dd < 1.8f) {
        float p = ((x * dx + y * dy) - pmin) / (pmax - pmin);
        float mask = std::max(std::clamp((p - .66f) / .2f, 0.f, 1.f), std::clamp((.34f - p) / .2f, 0.f, 1.f));
        float cov = std::clamp(1.3f + .5f - dd, 0.f, 1.f) * .2f * mask;
        c = mix(c, {0, 0, 0, 255}, cov);
      }
      uint8_t* q = px + y * s->pitch + x * 4;
      q[0] = c.r, q[1] = c.g, q[2] = c.b, q[3] = 255;
    }
  }
  // ghost: the game's short name in giant outlined Anton (UI-SPEC §3 "Fantôme")
  if (TTF_Font* f = text::raw_font(text::ANTON, 620)) {
    TTF_SetFontOutline(f, 3);
    SDL_Color col{t.gs.r, t.gs.g, t.gs.b, 255};
    std::string ghost = t.id == "is" ? "SIN" : "BATSU";
    SDL_Surface* g = TTF_RenderText_Blended(f, ghost.c_str(), 0, col);
    TTF_SetFontOutline(f, 0);
    if (g) {
      SDL_SetSurfaceAlphaMod(g, t.gs.a);
      SDL_SetSurfaceBlendMode(g, SDL_BLENDMODE_BLEND);
      SDL_Rect dst{t.id == "is" ? 420 : w - 430 - g->w, -170, g->w, g->h};
      SDL_BlitSurface(g, nullptr, s, &dst);
      SDL_DestroySurface(g);
    }
  }
  SDL_Texture* tex = SDL_CreateTextureFromSurface(r, s);
  SDL_DestroySurface(s);
  if (tex) SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
  return tex;
}

}  // namespace p2::ui
