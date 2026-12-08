#include "ui/app.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <ctime>

#include "art.h"
#include "catalogue.h"
#include "cli.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "ui/audio.h"
#include "ui/text.h"

namespace p2::ui {

bool take_pick(int& kind, std::string& path);

static Clock g_clock;
Clock& clock() { return g_clock; }
static App g_app;
App& app() { return g_app; }

using namespace text;

std::string region_name(const std::string& disc_id) {
  std::string n = replace_all(disc_id, "-", "");
  if (n == "ULES01557") return tr("r_eu");
  if (n == "ULUS10584") return tr("r_us");
  if (n.empty()) return "";
  return tr("r_jp");
}

std::string patch_label(const std::string& id, bool with_name) {
  const Patch* p = find_patch(id);
  if (!p) return id;
  std::string name = expand(p->name);
  return with_name ? p->code + " · " + name : p->code;
}

Device App::glyph_device() const {
  int forced = store().launcher.glyphs;
  if (forced == 1) return Device::Xbox;
  if (forced == 2) return Device::PlayStation;
  if (forced == 3) return Device::Nintendo;
  if (forced == 0 && in.last == Device::Keyboard && !in.pads.empty() && paths().recomplauncher) {
    std::string pad = lower(getenv_str("RECOMPLAUNCHER_PAD"));
    if (pad.find("play") != std::string::npos || pad == "ps") return Device::PlayStation;
    if (pad.find("nintendo") != std::string::npos || pad.find("switch") != std::string::npos) return Device::Nintendo;
  }
  return in.last;
}

// --- widgets and focus ------------------------------------------------------------------

void App::reg(Widget w) { widgets.push_back(std::move(w)); }
void App::reg(const std::string& id, Rect r, Zone z, std::function<void()> act, std::function<void(int)> adj,
              std::function<void()> reset) {
  Widget w;
  w.id = id;
  w.r = r;
  w.zone = z;
  w.act = std::move(act);
  w.adjustable = (bool)adj;
  w.adj = std::move(adj);
  w.reset = std::move(reset);
  widgets.push_back(std::move(w));
}

float App::focus_t(const std::string& id, double dur) {
  Tween& t = fx[id];
  t.set(foc == id ? 1.f : 0.f, reduced() ? 1 : dur, eo);
  return t.value();
}

float App::press_k(const std::string& id) {
  auto it = pressed.find(id);
  if (it == pressed.end()) return 1;
  double p = prog(it->second, 140);
  return 1 - .06f * (float)std::sin(p * 3.14159);
}

float App::nudge_x(const std::string& id) {
  auto it = nudged.find(id);
  if (it == nudged.end()) return 0;
  double p = prog(it->second, 280);
  if (p >= 1) return 0;
  if (p < .25) return float(-6 * (p / .25));
  if (p < .5) return float(-6 + 11 * ((p - .25) / .25));
  if (p < .75) return float(5 - 8 * ((p - .5) / .25));
  return float(-3 + 3 * ((p - .75) / .25));
}

void App::nudge(const std::string& id) {
  nudged[id] = now();
  audio::play("err");
  dirty = true;
}

void App::set_focus(const std::string& id, Zone z, bool sound) {
  if (foc == id) return;
  foc = id;
  foc_zone = z;
  if (sound) audio::play("move");
  dirty = true;
}

void App::focus_first(Zone z) {
  for (auto& w : live)
    if (w.zone == z) {
      set_focus(w.id, z, false);
      return;
    }
  foc_zone = z;
  foc.clear();
}

void App::toast(const std::string& t) {
  toasts.push_back({t, now()});
  if (toasts.size() > 4) toasts.erase(toasts.begin());
  dirty = true;
}

void App::confirm(const std::string& title, const std::string& text, std::vector<ModalButton> buttons,
                  std::function<void()> on_back) {
  Modal m;
  m.title = title;
  m.text = text;
  m.buttons = std::move(buttons);
  m.on_back = std::move(on_back);
  m.t0 = now();
  saved_focus["modal_ret"] = foc;
  modals.push_back(std::move(m));
  foc = "mdl_0";
  foc_zone = Zone::Mdl;
  audio::play("ok");
  dirty = true;
}

static std::string screen_key(Screen s, GameId g) {
  return std::to_string((int)s) + "/" + gid_str(g);
}

void App::go(Screen s, bool forward) {
  saved_focus[screen_key(screen, game)] = foc;
  saved_focus["zone" + screen_key(screen, game)] = std::to_string((int)foc_zone);
  screen = s;
  sweep_t0 = now();
  sweep_fwd = forward;
  enter_t0 = now();
  auto it = saved_focus.find(screen_key(s, game));
  foc = it != saved_focus.end() ? it->second : "";
  auto iz = saved_focus.find("zone" + screen_key(s, game));
  foc_zone = iz != saved_focus.end() ? (Zone)std::stoi(iz->second)
             : s == Screen::Home   ? Zone::Home
             : s == Screen::Hub    ? Zone::Cats
             : s == Screen::Wizard ? Zone::Wiz
                                   : Zone::Set;
  audio::play(forward ? "go" : "back");
  dirty = true;
}

void App::switch_game(GameId gid) {
  if (gid == game) return;
  saved_focus[screen_key(screen, game)] = foc;
  game = gid;
  seam.set(gid == GameId::EP ? 1.f : 0.f, reduced() ? 1 : 720, io);
  switch_t0 = now();
  auto it = saved_focus.find(screen_key(screen, game));
  foc = it != saved_focus.end() ? it->second : "";
  store().launcher.last_game = gid_str(gid);
  audio::play("sw");
  dirty = true;
}

void App::refresh_art(GameId gid) {
  Theme& t = th[(int)gid];
  GameArt art = load_game_art(gid);
  auto load = [](const std::string& png) -> SDL_Surface* {
    return png.empty() ? nullptr : SDL_LoadPNG_IO(SDL_IOFromConstMem(png.data(), png.size()), true);
  };
  SDL_Surface* pic = load(art.pic1);
  // the character sits on the right of PIC1: keep it inside the game's own panel
  float ax = gid == GameId::IS ? -250.f : -330.f;
  if (t.bg) SDL_DestroyTexture(t.bg);
  t.bg = bake_background(g.r, t, pic, ax);
  if (pic) SDL_DestroySurface(pic);
  if (t.icon) SDL_DestroyTexture(t.icon);
  t.icon = nullptr;
  if (SDL_Surface* ic = load(art.icon0)) {
    t.icon = SDL_CreateTextureFromSurface(g.r, ic);
    if (t.icon) SDL_SetTextureScaleMode(t.icon, SDL_SCALEMODE_LINEAR);
    SDL_DestroySurface(ic);
  }
  dirty = true;
}

void App::open_hub(int category, const std::string& focus_id) {
  cat = category;
  cat_t0 = now();
  go(Screen::Hub, true);
  if (!focus_id.empty()) {
    foc = focus_id;
    foc_zone = Zone::Pan;
  } else {
    foc = "cat_" + std::to_string(category);
    foc_zone = Zone::Cats;
  }
}

void App::open_settings() {
  if (screen == Screen::Settings) return;
  settings_from = screen;
  go(Screen::Settings, true);
}

void App::apply_motion_setting() {
  int m = store().launcher.motion;
  bool sys_reduced = false;
  BOOL anim = TRUE;  // Windows "Show animations in Windows"
  if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim, 0)) sys_reduced = !anim;
  clock().reduced = m == 1 || (m == 0 && sys_reduced);
}

void App::persist() {
  store().save_launcher();
  store().save_games();
}

// --- shared drawing ---------------------------------------------------------------------

// style: 0 home (fg on theme), 1 big (JOUER), 2 dark (on white panel), 3 light (on black), 4 big dark
float App::button(const std::string& id, const std::string& label, const std::string& sub, float x, float y,
                  int style, Zone z, std::function<void()> act, float min_w, float alpha) {
  Theme& t = T();
  bool big = style == 1 || style == 4;
  float size = big ? 78 : 30, subsize = big ? 19 : 15;
  float tw = dwidth(g, label, size);
  float sw = sub.empty() ? 0 : width(g, BC_SB, subsize, sub);
  float padx = big ? 34 : 22;
  float w = std::max({tw, sw, min_w - 2 * padx}) + 2 * padx;
  float h = (big ? 10 + size * .95f + 12 : 4 + size + 5) + (sub.empty() ? 0 : subsize * 1.15f + 2);
  float f = focus_t(id);
  float pk = press_k(id);
  float nx = nudge_x(id);
  x += nx;
  Outline o = make_outline(id + label, big);
  Col fill, txt, txt_on;
  switch (style) {
    case 1: fill = f > .5f ? t.fg : t.fgi; txt = t.fg; txt_on = t.ft; break;
    case 2: fill = {17, 17, 17, 255}; txt = {17, 17, 17, 255}; txt_on = t.c2; break;
    case 3: fill = {255, 255, 255, 255}; txt = {255, 255, 255, 255}; txt_on = {17, 17, 17, 255}; break;
    case 4: fill = f > .5f ? t.ink : Col{17, 17, 17, 255}; txt = {255, 255, 255, 255}; txt_on = t.on; break;
    default: fill = t.fg; txt = t.fg; txt_on = t.ft; break;
  }
  g.alpha = alpha;
  float cx = x + w / 2, cy = y + h / 2;
  auto P = [&](V2 frac, float grow) {
    float bx = x - 6 + frac.x * (w + 12) * grow, by = y - 3 + frac.y * (h + 6);
    V2 p{bx, by};
    p.x -= (p.y - cy) * kSkew;  // skewX(-10deg)
    return V2{cx + (p.x - cx) * pk, cy + (p.y - cy) * pk};
  };
  bool always = big;  // the big button always shows its plate
  float grow = always ? 1 : f;
  if (grow > .01f) {
    std::vector<V2> q = {P(o.c[0], 1), P({o.c[0].x + (o.c[1].x - o.c[0].x) * grow, o.c[1].y}, 1),
                         P({o.c[3].x + (o.c[2].x - o.c[3].x) * grow, o.c[2].y}, 1), P(o.c[3], 1)};
    if (big) {  // hard shadow following the outline
      std::vector<V2> sh = q;
      for (auto& p : sh) p = p + V2{8, 8};
      g.fill_poly(sh, style == 4 ? t.ink : t.fg);
    }
    g.fill_poly(q, fill);
  }
  Col tc = mix(txt, txt_on, std::min(1.f, f * 1.6f));
  if (style == 1) tc = f > .5f ? t.ft : t.fg;
  if (style == 4) tc = f > .5f ? t.on : Col{255, 255, 255, 255};
  float tx = x + padx + o.tx * f, ty = y + (big ? 10 : 4) + o.ty * f;
  Col sh = style == 0 ? (t.id == "is" ? Col{0, 0, 0, 190} : Col{255, 255, 255, 140}) : Col{0, 0, 0, 0};
  ddraw(g, label, size, tx, ty, tc, f, 0, (style == 0 && f < .5f) ? &sh : nullptr, {3, 3});
  if (!sub.empty()) draw(g, BC_SB, subsize, sub, tx, ty + size * (big ? .98f : 1.02f), with_a(tc, .92f));
  if (f > .01f && !big) {
    float s = (float)bk(std::min(1.0, prog(0, 0) + f)) * 32;
    g.star(x + w + 4, y - 2, s * f, -90 * (1 - f), t.c2);
  }
  g.alpha = 1;
  Widget wd;
  wd.id = id;
  wd.r = {x - 6, y - 3, w + 12, h + 6};
  wd.zone = z;
  wd.act = std::move(act);
  reg(std::move(wd));
  return h;
}

void App::glyph(Act a, float x, float cy, float* w_out) {
  Device d = glyph_device();
  Col white{255, 255, 255, 255}, black{11, 11, 12, 255};
  float w = 0;
  auto keycap = [&](const std::string& s) {
    float tw = width(g, BC_B, 15, s);
    float kw = std::max(22.f, tw + 12);
    g.rect(x, cy - 11 + 3, kw, 22, {119, 119, 119, 255});
    g.rect(x, cy - 11, kw, 22, white);
    draw(g, BC_B, 15, s, x + kw / 2, cy - 10, black, 1);
    w = kw;
  };
  auto arrows = [&](int dir) {  // dir: 0 up/down, 1 left/right
    float s = 9;
    if (dir == 1) {
      g.fill_poly({{x, cy}, {x + s, cy - s}, {x + s, cy + s}}, white);
      g.fill_poly({{x + 2 * s + 6, cy}, {x + s + 6, cy - s}, {x + s + 6, cy + s}}, white);
      w = 2 * s + 6;
    } else {
      g.fill_poly({{x + s, cy - 11}, {x, cy - 2}, {x + 2 * s, cy - 2}}, white);
      g.fill_poly({{x + s, cy + 11}, {x, cy + 2}, {x + 2 * s, cy + 2}}, white);
      w = 2 * s;
    }
  };
  if (a == Act::Up || a == Act::Down) {
    if (d == Device::Keyboard) {
      keycap("↑");
      float w1 = w;
      x += w1 + 3;
      keycap("↓");
      w += w1 + 3;
    } else {
      arrows(0);
    }
  } else if (a == Act::Left || a == Act::Right) {
    if (d == Device::Keyboard) {
      keycap("←");
      float w1 = w;
      x += w1 + 3;
      keycap("→");
      w += w1 + 3;
    } else {
      arrows(1);
    }
  } else if (d == Device::Keyboard) {
    std::string k = a == Act::A ? tr("k_enter") : a == Act::B ? tr("k_esc") : a == Act::X ? "R" : a == Act::LB ? "Q"
                  : a == Act::RB ? "E" : a == Act::Start ? "P" : "Y";
    keycap(k);
  } else if (a == Act::LB || a == Act::RB) {
    std::string s = d == Device::PlayStation ? (a == Act::LB ? "L1" : "R1")
                    : d == Device::Nintendo ? (a == Act::LB ? "L" : "R") : (a == Act::LB ? "LB" : "RB");
    float tw = width(g, BC_B, 14, s) + 14;
    g.fill_poly({{x + 5, cy - 10}, {x + tw - 5, cy - 10}, {x + tw, cy}, {x + tw - 5, cy + 10}, {x + 5, cy + 10}, {x, cy}}, white);
    draw(g, BC_B, 14, s, x + tw / 2, cy - 9, black, 1);
    w = tw;
  } else if (a == Act::Start || a == Act::Select) {
    std::string s = d == Device::PlayStation ? (a == Act::Start ? "OPTIONS" : "SHARE")
                    : d == Device::Nintendo ? (a == Act::Start ? "+" : "−") : (a == Act::Start ? "≡" : "⧉");
    float tw = std::max(22.f, width(g, BC_B, 14, s) + 12);
    g.circle(x + 11, cy, 11, white);
    if (tw > 22) g.rect(x + 11, cy - 11, tw - 22, 22, white), g.circle(x + tw - 11, cy, 11, white);
    draw(g, BC_B, 15, s, x + tw / 2, cy - 10, black, 1);
    w = tw;
  } else {
    g.circle(x + 11, cy, 11, white);
    if (d == Device::PlayStation) {
      Col c = black;
      if (a == Act::A) {  // cross
        g.fill_poly({{x + 6, cy - 4}, {x + 8, cy - 6}, {x + 16, cy + 4}, {x + 14, cy + 6}}, c);
        g.fill_poly({{x + 14, cy - 6}, {x + 16, cy - 4}, {x + 8, cy + 6}, {x + 6, cy + 4}}, c);
      } else if (a == Act::B) {
        g.circle(x + 11, cy, 6, c);
        g.circle(x + 11, cy, 4, white);
      } else if (a == Act::X) {
        g.rect_outline(x + 5.5f, cy - 5.5f, 11, 11, 2, c);
      } else {
        g.fill_poly({{x + 11, cy - 7}, {x + 17, cy + 5}, {x + 5, cy + 5}}, c);
        g.fill_poly({{x + 11, cy - 3}, {x + 14, cy + 3}, {x + 8, cy + 3}}, white);
      }
    } else {
      std::string s;
      if (d == Device::Nintendo) s = a == Act::A ? "B" : a == Act::B ? "A" : a == Act::X ? "Y" : "X";
      else s = a == Act::A ? "A" : a == Act::B ? "B" : a == Act::X ? "X" : "Y";
      draw(g, BC_B, 16, s, x + 11, cy - 10, black, 1);
    }
    w = 22;
  }
  if (w_out) *w_out = w;
}

void App::top_bar(bool show_tabs) {
  Col white{255, 255, 255, 255}, black{11, 11, 12, 255};
  // left: launcher chip
  g.fill_poly({{14, 14}, {176, 14}, {168, 44}, {6, 44}}, black);
  g.star(30, 29, 14, 0, T().c2);
  draw(g, BC_B, 17, "P2 LAUNCHER", 42, 19, white);
  if (show_tabs) {
    std::string a = "INNOCENT SIN", b = "ETERNAL PUNISHMENT";
    float wa = width(g, BC_B, 17, a) + 2.0f * 12, wb = width(g, BC_B, 17, b) + 2.0f * 12;
    float gl = 28, total = gl + 8 + wa + 8 + wb + 8 + gl + 24;
    float x0 = W / 2 - total / 2;
    g.fill_poly({{x0 + 10, 14}, {x0 + total, 14}, {x0 + total - 10, 46}, {x0, 46}}, black);
    float x = x0 + 14, gw;
    glyph(Act::LB, x, 30, &gw);
    reg({"tab_lb", {x, 18, gw, 24}, Zone::Top, false, false, [this] { switch_game(GameId::IS); }});
    x += gw + 8;
    for (int i = 0; i < 2; ++i) {
      bool on = (int)game == i;
      const std::string& s = i == 0 ? a : b;
      float tw = i == 0 ? wa : wb;
      if (on) g.skew_rect(x, 20, tw, 22, white);
      draw(g, BC_B, 17, s, x + tw / 2, 22, on ? black : Col{157, 157, 157, 255}, 1);
      GameId gid = (GameId)i;
      reg({"tab_" + std::to_string(i), {x, 18, tw, 26}, Zone::Top, false, false, [this, gid] { switch_game(gid); }});
      x += tw + 8;
    }
    glyph(Act::RB, x, 30, &gw);
    reg({"tab_rb", {x, 18, gw, 24}, Zone::Top, false, false, [this] { switch_game(GameId::EP); }});
  }
  // right: settings
  std::string s = tr("m_set");
  float sw = width(g, BC_B, 17, s);
  float gw = 0;
  float x1 = W - 24 - sw - 34 - 22;
  g.fill_poly({{x1 + 6, 14}, {W - 14, 14}, {W - 20, 44}, {x1, 44}}, black);
  glyph(Act::Start, x1 + 14, 29, &gw);
  draw(g, BC_B, 17, s, x1 + 14 + gw + 10, 19, white);
  reg({"top_set", {x1, 14, W - 14 - x1, 30}, Zone::Top, false, false, [this] { open_settings(); }});
}

void App::help_bar() {
  Col white{255, 255, 255, 255};
  g.fill_poly({{0, H - 54 + 12}, {W, H - 54}, {W, H}, {0, H}}, {11, 11, 12, 255});
  float x = 34, cy = H - 22;
  for (auto& h : help) {
    float x0 = x, gw = 0;
    glyph(h.a, x, cy, &gw);
    x += gw;
    if (h.a2 != Act::None) {
      x += 4;
      glyph(h.a2, x, cy, &gw);
      x += gw;
    }
    x += 8;
    float tw = draw(g, BC_B, 17, h.label, x, cy - 11, white);
    x += tw;
    Act a = h.a;
    reg({"help_" + std::string(act_name(a)), {x0, cy - 14, x - x0, 28}, Zone::Top, false, false, [this, a] { on_action(a); }});
    x += 26;
  }
  std::string right = in.pads.empty() ? tr("kb") : in.pad_name;
  if (paths().recomplauncher) right = "RecompLauncher · " + right;
  draw(g, BC_B, 15, right, W - 26, cy - 10, {170, 170, 170, 255}, 2);
}

void App::paper_tag(float x, float y, bool ready, float rot, float scale) {
  Theme& t = T();
  std::string s = ready ? tr("st_ready") : tr("st_prep");
  float sz = 24 * scale;
  float tw = dwidth(g, s, sz);
  float w = tw + (20 + 12 + 22) * scale, h = 41 * scale;
  V2 c{x + w / 2, y + h / 2};
  auto quad = [&](float dx, float dy) {
    std::vector<V2> q = {{x + .02f * w + dx, y + .10f * h + dy}, {x + w + dx, y + dy}, {x + .97f * w + dx, y + h + dy},
                         {x + dx, y + .88f * h + dy}};
    for (auto& p : q) p = rotate(p, c, rot);
    return q;
  };
  g.fill_poly(quad(5, 5), ready ? Col{255, 255, 255, 255} : t.ink);
  g.fill_poly(quad(0, 0), ready ? t.c2 : Col{255, 255, 255, 255});
  V2 sp = rotate({x + 22 * scale, y + h / 2}, c, rot);
  g.star(sp.x, sp.y, 18 * scale, rot, ready ? Col{11, 11, 12, 255} : t.ink);
  ddraw(g, s, sz, x + 36 * scale, y + 6 * scale + (rot * .3f), {11, 11, 12, 255});
}

void App::stars_decor(float seed, Rect a, Col c) {
  Mulberry m((uint32_t)(seed * 1000) + 7);
  for (int i = 0; i < 7; ++i) {
    float x = a.x + m.next() * a.w, y = a.y + m.next() * a.h, s = 10 + m.next() * 26;
    float per = 2600 + m.next() * 2400, ph = m.next() * per;
    float k = 1, rot = 0;
    if (!reduced()) {
      double t = std::fmod(now() + ph, per) / per;
      k = .82f + .24f * (float)(.5 + .5 * std::sin(t * 6.2831853));
      rot = 8 * (float)std::sin(t * 6.2831853);
    }
    g.star(x, y, s * k, rot, i % 3 == 0 ? Col{255, 255, 255, 230} : c);
  }
}

// Home-made typographic title (UI-SPEC §2 "titre typographique maison"): PERSONA2 in Anton,
// letters dropping in, kanji stamp 罪 / 罰, spaced subtitle. No Atlus artwork.
void App::logo(float x, float y, float width, GameId gid, double t0, bool big, int align) {
  Theme& t = th[(int)gid];
  float sc = width / 820.f;
  float size = 142 * sc;
  const char* letters[8] = {"P", "E", "R", "S", "O", "N", "A", "2"};
  static const float rots[8] = {-14, 9, -6, 12, -10, 7, -12, 10};
  float lw[8], total = 0;
  for (int i = 0; i < 8; ++i) total += (lw[i] = text::width(g, ANTON, size, letters[i]) * .98f);
  float stamp_w = 128 * sc, gap = 18 * sc;
  float full = total + gap + stamp_w;
  float x0 = align == 2 ? x - full : x;
  bool hub = !big;
  double per = hub ? 40 : 55, base = hub ? 0 : 200;
  float cx = x0;
  Col sh = t.fgi;
  for (int i = 0; i < 8; ++i) {
    double p = prog(t0, 600, base + i * per);
    float e = (float)bk(p);
    float dy = -90 * sc * (1 - e);
    float rot = rots[i] * (1 - e);
    float s = 1.3f - .3f * e;
    Tex tx = text::get(g, ANTON, size * s, letters[i]);
    float ox = (lw[i] - tx.w) / 2;
    g.alpha = std::min(1.f, (float)p * 3);
    // idle glitch: 3 % of a 9 s cycle, staggered 1.07 s
    float gx = 0, gr = 0;
    if (!reduced() && p >= 1) {
      double cyc = std::fmod(now() + i * 1070, 9000) / 9000;
      if (cyc < .03) gx = 5 * sc, gr = (i % 2 ? 5.f : -5.f);
      clock().busy = clock().busy || false;
    }
    g.texture(tx.t, cx + ox + 7 * sc + gx, y + dy + 7 * sc, tx.w, tx.h, sh, rot + gr);
    g.texture(tx.t, cx + ox + gx, y + dy, tx.w, tx.h, t.fg, rot + gr);
    cx += lw[i];
  }
  g.alpha = 1;
  // kanji stamp
  {
    double p = prog(t0, 500, hub ? 300 : 780);
    float e = (float)bk(p);
    float s = 2.4f - 1.4f * e;
    float rot = -4 - 16 * (1 - e);
    float bw = stamp_w * s, bh = 154 * sc * s;
    float sx = x0 + total + gap + stamp_w / 2, sy = y + 8 * sc + 154 * sc / 2;
    g.alpha = std::min(1.f, (float)p * 2.5f);
    auto box = [&](float dx, float dy, float inset, Col c) {
      std::vector<V2> q = {{sx - bw / 2 + inset + dx, sy - bh / 2 + inset + dy}, {sx + bw / 2 - inset + dx, sy - bh / 2 + inset + dy},
                           {sx + bw / 2 - inset + dx, sy + bh / 2 - inset + dy}, {sx - bw / 2 + inset + dx, sy + bh / 2 - inset + dy}};
      for (auto& v : q) v = rotate(v, {sx + dx, sy + dy}, rot);
      g.fill_poly(q, c);
    };
    box(9 * sc, 9 * sc, 0, t.fgi);
    box(0, 0, 0, {11, 11, 12, 255});
    box(0, 0, 6 * sc * s, {255, 255, 255, 255});
    Tex k = text::get(g, DELA, 112 * sc * s, t.kanji);
    g.texture(k.t, sx - k.w / 2, sy - k.h / 2, k.w, k.h, {11, 11, 12, 255}, rot);
    g.alpha = 1;
  }
  // subtitle, spaced over the letters' width
  {
    double p = prog(t0, 550, hub ? 200 : 620);
    float e = (float)eo(p);
    float ssize = 31 * sc;
    std::string sub = t.subtitle;
    float raw = text::width(g, BARLOW_B, ssize, sub);
    int n = 0;
    for (unsigned char c : sub) n += (c & 0xC0) != 0x80;
    float spacing = n > 1 ? (total - raw) / (n - 1) : 0;
    g.alpha = e;
    float sx = x0 - 60 * sc * (1 - e);
    draw(g, BARLOW_B, ssize, sub, sx + 3 * sc, y + size * 1.02f + 3 * sc, t.fgi, 0, 0, spacing);
    draw(g, BARLOW_B, ssize, sub, sx, y + size * 1.02f, t.fg, 0, 0, spacing);
    g.alpha = 1;
  }
}

// Generic row list on a panel (hub sections, launcher settings).
void App::draw_rows(const std::string& list, std::vector<Row>& rows, Rect a, Zone z, Col ink, bool dark) {
  const float rh = 52;
  Col txt = dark ? Col{255, 255, 255, 255} : Col{17, 17, 17, 255};
  Col sub = {154, 154, 154, 255};
  // content height and focused row position for auto-scroll
  float total = 0, fy = -1, fh = 0;
  for (auto& r : rows) {
    float h = r.kind == Row::Section ? 44 : rh;
    if (r.id == foc) fy = total, fh = h;
    total += h;
  }
  Tween& st = scroll_tw[list];
  float target = st.to;
  if (fy >= 0) {
    if (fy - target < 14) target = std::max(0.f, fy - (fy > 0 ? 60 : 0));
    if (fy + fh + 40 > target + a.h) target = fy + fh + 40 - a.h;
  }
  target = std::clamp(target, 0.f, std::max(0.f, total - a.h));
  st.set(target, reduced() ? 1 : 260, eo);
  float sc = st.value();
  double p_enter = prog(cat_t0, 380);
  g.clip(a);
  float y = a.y - sc;
  int idx = 0;
  for (auto& r : rows) {
    float h = r.kind == Row::Section ? 44 : rh;
    double pr = prog(cat_t0, 380, 24 * idx);
    float slide = 36 * (1 - (float)eo(pr));
    g.alpha = (float)std::min(1.0, pr * 2 + (p_enter >= 1 ? 1 : 0));
    float x = a.x + slide;
    if (r.kind == Row::Section) {
      g.star(x + 10, y + 26, 14, 0, ink);
      draw(g, BC_B, 16, r.label, x + 24, y + 16, sub);
      y += h;
      ++idx;
      continue;
    }
    float f = focus_t(r.id);
    float nx = nudge_x(r.id);
    if (f > .01f) {
      float fw = (a.w - 8) * f;
      g.skew_rect(x + 4 + nx, y + 5, fw, rh - 10, ink);
    }
    Col tc = mix(r.danger ? ink : txt, {255, 255, 255, 255}, std::min(1.f, f * 1.6f));
    if (dark && f > .5f) tc = {17, 17, 17, 255};
    std::string label = ellipsize(g, BC_SB, 21, r.label, a.w * .48f);
    draw(g, BC_SB, 21, label, x + 26 + nx, y + 13, tc);
    float vx = a.x + a.w - 28 + nx;
    Col vc = f > .5f ? (dark ? Col{17, 17, 17, 255} : Col{255, 255, 255, 255}) : (r.kind == Row::Info ? sub : txt);
    Col arrow = f > .5f ? vc : ink;
    switch (r.kind) {
      case Row::Choice:
      case Row::Bind: {
        bool listening = r.kind == Row::Bind && listen_bind >= 0 && r.id == foc;
        std::string v = listening ? tr("listen") : r.value;
        if (listening && !reduced() && std::fmod(now() - listen_t0, 700) > 350) vc = with_a(vc, .35f), clock().busy = true;
        if (listening) clock().busy = true;
        float tw = width(g, BC_B, 20, v);
        const bool arrows = r.kind == Row::Choice && r.adjust;  // a choice with a single option shows no arrows
        if (arrows) {
          g.fill_poly({{vx, y + 26}, {vx - 8, y + 18}, {vx - 8, y + 34}}, arrow);
          vx -= 18;
        }
        Tween& vt = fx[r.id + "#v"];
        float off = vt.value();
        g.alpha = std::max(0.f, 1 - std::fabs(off) / 18.f);
        draw(g, BC_B, 20, v, vx - tw + off, y + 14, vc);
        g.alpha = 1;
        if (arrows) g.fill_poly({{vx - tw - 18, y + 26}, {vx - tw - 10, y + 18}, {vx - tw - 10, y + 34}}, arrow);
        break;
      }
      case Row::Toggle: {
        Tween& tt = fx[r.id + "#t"];
        tt.set(r.on ? 1.f : 0.f, reduced() ? 1 : 250, bk);
        float t = tt.value();
        float sw = 52, sh = 24, sx = vx - sw;
        g.skew_rect(sx, y + 14, sw, sh, r.on ? (f > .5f ? Col{255, 255, 255, 255} : ink) : Col{207, 207, 207, 255});
        g.skew_rect(sx + 3 + t * (sw - 26), y + 17, 20, sh - 6, f > .5f && r.on ? ink : Col{255, 255, 255, 255});
        draw(g, BC_B, 18, r.on ? tr("v_on") : tr("v_off"), sx - 12, y + 15, vc, 2);
        break;
      }
      case Row::Slider: {
        float segw = 14, gap = 4, sx = vx - r.n * (segw + gap);
        for (int i = 0; i < r.n; ++i) {
          bool fill = i < r.cur;
          g.skew_rect(sx + i * (segw + gap), y + 17, segw, 18,
                      fill ? (f > .5f ? Col{255, 255, 255, 255} : ink) : Col{214, 214, 214, 255});
        }
        draw(g, BC_B, 20, r.value, sx - 12, y + 14, vc, 2);
        break;
      }
      case Row::Action:
        g.fill_poly({{vx, y + 26}, {vx - 9, y + 17}, {vx - 9, y + 35}}, arrow);
        if (!r.value.empty()) draw(g, BC_B, 20, r.value, vx - 18, y + 14, vc, 2);
        break;
      case Row::Info:
        draw(g, BC_B, 20, ellipsize(g, BC_B, 20, r.value, a.w * .46f), vx, y + 14, vc, 2);
        break;
      default: break;
    }
    g.alpha = 1;
    // register (visible part only)
    if (y + h > a.y && y < a.y + a.h) {
      Widget w;
      w.id = r.id;
      w.r = {a.x, std::max(y, a.y), a.w, std::min(y + h, a.y + a.h) - std::max(y, a.y)};
      w.zone = z;
      w.act = r.act;
      if (r.adjust) {
        auto adj = r.adjust;
        std::string id = r.id;
        w.adjustable = r.kind != Row::Bind;
        w.adj = [this, adj, id](int d) {
          fx[id + "#v"].from = d * 18.f;
          fx[id + "#v"].to = 0;
          fx[id + "#v"].t0 = now();
          fx[id + "#v"].dur = reduced() ? 1 : 220;
          adj(d);
        };
        if (!w.act && r.kind == Row::Toggle) w.act = [adj] { adj(1); };
        if (!w.act && r.kind == Row::Choice) {
          auto a2 = w.adj;
          w.act = [a2] { a2(1); };
        }
        auto a3 = w.adj;
        w.click_x = [a3](float fxp) { a3(fxp < .5f ? -1 : 1); };
      }
      w.reset = r.reset;
      reg(std::move(w));
    } else if (r.id == foc) {
      // keep the focused row navigable even when scrolled out (it will scroll back in)
      Widget w;
      w.id = r.id;
      w.r = {a.x, y < a.y ? a.y - 1 : a.y + a.h, a.w, 1};
      w.zone = z;
      reg(std::move(w));
    }
    y += h;
    ++idx;
  }
  g.unclip();
  // fades top / bottom
  Col bg = dark ? Col{11, 11, 12, 255} : Col{255, 255, 255, 255};
  if (sc > 1) g.fill_poly_grad({{a.x, a.y}, {a.x + a.w, a.y}, {a.x + a.w, a.y + 40}, {a.x, a.y + 40}}, {bg, bg, with_a(bg, 0), with_a(bg, 0)});
  if (total - sc > a.h + 1)
    g.fill_poly_grad({{a.x, a.y + a.h - 48}, {a.x + a.w, a.y + a.h - 48}, {a.x + a.w, a.y + a.h}, {a.x, a.y + a.h}},
                     {with_a(bg, 0), with_a(bg, 0), bg, bg});
  // description of the focused row
  for (auto& r : rows)
    if (r.id == foc && !r.desc.empty()) scroll["desc:" + list] = 1;
}

void App::draw_toasts() {
  float y = H - 70;
  for (int i = (int)toasts.size() - 1; i >= 0; --i) {
    Toast& t = toasts[i];
    double age = now() - t.t0;
    if (age > 2800 + 350) {
      toasts.erase(toasts.begin() + i);
      continue;
    }
    float e = age < 2800 ? (float)eo(prog(t.t0, 400)) : 1 - (float)io(prog(t.t0 + 2800, 350));
    clock().busy = true;
    float tw = width(g, BARLOW_SB, 17, t.text);
    float w = tw + 60, h = 44;
    float x = W - 24 - w + (1 - e) * (w + 40);
    y -= h + 8;
    g.fill_poly({{x + 10, y}, {x + w, y}, {x + w - 10, y + h}, {x, y + h}}, {11, 11, 12, 240});
    g.star(x + 24, y + h / 2, 16, 0, T().c2);
    draw(g, BARLOW_SB, 17, t.text, x + 40, y + 11, {255, 255, 255, 255});
  }
}

void App::draw_sweep() {
  double p = prog(sweep_t0, 500);
  if (p >= 1 || reduced()) {
    if (reduced() && p < 1) {  // fade instead of a sweep
      g.rect(0, 0, W, H, {5, 5, 5, (uint8_t)(255 * (1 - prog(sweep_t0, 160)))});
    }
    return;
  }
  float e = (float)io(p);
  float x = sweep_fwd ? 1340 - 1600 * e : -260 + 1600 * e;
  float sk = 720 * .1673f;
  auto band = [&](float bx, float w, Col c) {
    g.fill_poly({{bx + sk / 2, -40}, {bx + w + sk / 2, -40}, {bx + w - sk / 2, 760}, {bx - sk / 2, 760}}, c);
  };
  // the old screen is gone; the area not yet uncovered is painted black
  if (sweep_fwd) g.fill_poly({{x + sk / 2, -40}, {W + 400, -40}, {W + 400, 760}, {x - sk / 2, 760}}, {5, 5, 5, 255});
  else g.fill_poly({{-400, -40}, {x + 90 + sk / 2, -40}, {x + 90 - sk / 2, 760}, {-400, 760}}, {5, 5, 5, 255});
  if (sweep_fwd) {
    band(x, 14, {255, 255, 255, 255});
    band(x + 14, 56, {0, 0, 0, 255});
    band(x + 70, 20, T().c2);
  } else {
    band(x + 76, 14, {255, 255, 255, 255});
    band(x + 20, 56, {0, 0, 0, 255});
    band(x, 20, T().c2);
  }
}

// --- frame and input ------------------------------------------------------------------

void App::frame() {
  g.begin(win);
  SDL_SetRenderDrawColor(g.r, 5, 5, 5, 255);
  SDL_RenderClear(g.r);
  widgets.clear();
  help.clear();
  switch (screen) {
    case Screen::Home: draw_home(); break;
    case Screen::Hub: draw_hub(); break;
    case Screen::Wizard: draw_wizard(); break;
    case Screen::Settings: draw_settings(); break;
  }
  if (!modals.empty()) {
    // modals capture the help bar
    help.clear();
    for (size_t i = 0; i < modals.size(); ++i) draw_modal(modals[i], i + 1 == modals.size());
  }
  if (launching.active) draw_launching();
  help_bar();
  draw_toasts();
  draw_sweep();
  // letterbox bars
  SDL_SetRenderDrawColor(g.r, 5, 5, 5, 255);
  if (g.ox > 0) {
    SDL_FRect l{0, 0, g.ox, (float)g.ph}, r{g.pw - g.ox, 0, g.ox, (float)g.ph};
    SDL_RenderFillRect(g.r, &l);
    SDL_RenderFillRect(g.r, &r);
  }
  if (g.oy > 0) {
    SDL_FRect t{0, 0, (float)g.pw, g.oy}, b{0, g.ph - g.oy, (float)g.pw, g.oy};
    SDL_RenderFillRect(g.r, &t);
    SDL_RenderFillRect(g.r, &b);
  }
  if (!shot_path.empty()) {
    if (SDL_Surface* s = SDL_RenderReadPixels(g.r, nullptr)) {
      SDL_SaveBMP(s, shot_path.c_str());
      SDL_DestroySurface(s);
    }
    shot_path.clear();
  }
  SDL_RenderPresent(g.r);
  live = widgets;
  // keep focus valid
  bool found = false;
  for (auto& w : live)
    if (w.id == foc) {
      found = true;
      foc_zone = w.zone;
    }
  // A dialog is opening: its buttons are only registered once its pop-in animation is done. Until then keep the
  // focus on them (mdl_0) instead of letting it jump to a widget hidden behind the dialog, which A would activate.
  if (!found && !modals.empty() && foc.rfind("mdl_", 0) == 0) found = true;
  if (!found) {
    Zone z = foc_zone;
    for (auto& w : live)
      if (w.zone == z) {
        foc = w.id;
        found = true;
        dirty = true;
        break;
      }
    if (!found)
      for (auto& w : live)
        if (w.zone != Zone::Top) {
          foc = w.id;
          foc_zone = w.zone;
          dirty = true;
          break;
        }
  }
}

void App::navigate(Act a) {
  const Widget* cur = nullptr;
  for (auto& w : live)
    if (w.id == foc) cur = &w;
  if (!cur) {
    focus_first(foc_zone);
    return;
  }
  float cx = cur->r.x + cur->r.w / 2, cy = cur->r.y + cur->r.h / 2;
  const Widget* best = nullptr;
  float best_s = 1e9f;
  bool vert = a == Act::Up || a == Act::Down;
  for (auto& w : live) {
    if (w.zone != cur->zone || w.id == cur->id) continue;
    float wx = w.r.x + w.r.w / 2, wy = w.r.y + w.r.h / 2;
    float d = a == Act::Up ? cy - wy : a == Act::Down ? wy - cy : a == Act::Left ? cx - wx : wx - cx;
    if (d < 4) continue;
    float perp = vert ? std::fabs(wx - cx) : std::fabs(wy - cy);
    float s = d + 2.2f * perp + (vert && w.prio ? -600 : 0);
    if (s < best_s) best_s = s, best = &w;
  }
  if (!best && vert) {
    int n = 0;
    const Widget *first = nullptr, *last = nullptr;
    for (auto& w : live)
      if (w.zone == cur->zone) {
        ++n;
        if (!first || w.r.y < first->r.y) first = &w;
        if (!last || w.r.y > last->r.y) last = &w;
      }
    if (n > 2) best = a == Act::Up ? last : first;
  }
  if (best) set_focus(best->id, best->zone);
  else nudge(foc);
}

void App::close_tester() {
  if (modals.empty() || modals.back().kind != Modal::Tester) return;
  modals.pop_back();
  foc = saved_focus["modal_ret"];
  foc_zone = Zone::Pan;
  for (auto& w : live)
    if (w.id == foc) foc_zone = w.zone;
  audio::play("back");
  dirty = true;
}

void App::on_action(Act a) {
  dirty = true;
  if (launching.active) return;  // the game has the hand; the overlay closes when it exits
  if (listen_bind >= 0) {
    if (a == Act::B) {
      listen_bind = -1;
      in.listening = false;
      audio::play("back");
    }
    return;
  }
  if (!modals.empty()) {
    Modal& m = modals.back();
    if (m.kind == Modal::Tester) {
      // A gamepad leaves by holding B (draw_modal). Without one (keyboard, mouse) Esc / Backspace / right click
      // would otherwise leave the player stuck in the tester.
      if (a == Act::B && (in.pads.empty() || in.last == Device::Keyboard)) close_tester();
      return;
    }
    if (a == Act::B) {
      auto fn = m.on_back;
      modals.pop_back();
      foc = saved_focus["modal_ret"];
      foc_zone = Zone::Home;
      for (auto& w : live)
        if (w.id == foc) foc_zone = w.zone;
      audio::play("back");
      if (fn) fn();
      return;
    }
    if (a == Act::Left || a == Act::Right || a == Act::Up || a == Act::Down) {
      navigate(a);
      return;
    }
    if (a == Act::A) {
      for (auto& w : live)
        if (w.id == foc && w.act) {
          pressed[foc] = now();
          audio::play("ok");
          w.act();
          return;
        }
    }
    return;
  }
  const Widget* cur = nullptr;
  for (auto& w : live)
    if (w.id == foc) cur = &w;
  // screen-level shortcuts
  if (a == Act::Start) {
    if (screen == Screen::Settings) {
      go(settings_from, false);
    } else if (screen != Screen::Wizard) {
      open_settings();
    }
    return;
  }
  switch (screen) {
    case Screen::Home:
      if (a == Act::Left || a == Act::LB) return switch_game(GameId::IS);
      if (a == Act::Right || a == Act::RB) return switch_game(GameId::EP);
      if (a == Act::B) return nudge(foc);
      break;
    case Screen::Hub:
      if (a == Act::LB || a == Act::RB) {
        cat = (cat + (a == Act::RB ? 1 : 6)) % 7;
        cat_t0 = now();
        audio::play("tab");
        if (foc_zone == Zone::Pan) {
          foc.clear();
          foc_zone = Zone::Pan;
        } else {
          foc = "cat_" + std::to_string(cat);
        }
        return;
      }
      if (a == Act::B) {
        if (foc_zone == Zone::Pan) {
          set_focus("cat_" + std::to_string(cat), Zone::Cats, false);
          audio::play("back");
        } else {
          go(Screen::Home, false);
        }
        return;
      }
      if (foc_zone == Zone::Cats && (a == Act::Right || a == Act::A)) {
        focus_first(Zone::Pan);
        audio::play("move");
        return;
      }
      if (foc_zone == Zone::Pan && a == Act::Left && !(cur && cur->adjustable)) {
        // leave the panel unless there is something on the left inside it
        bool left = false;
        if (cur)
          for (auto& w : live)
            if (w.zone == Zone::Pan && w.r.x + w.r.w / 2 < cur->r.x - 4 &&
                std::fabs((w.r.y + w.r.h / 2) - (cur->r.y + cur->r.h / 2)) < 60)
              left = true;
        if (!left) {
          set_focus("cat_" + std::to_string(cat), Zone::Cats);
          return;
        }
      }
      break;
    case Screen::Settings:
      if (a == Act::B) return go(settings_from, false);
      break;
    case Screen::Wizard:
      if (a == Act::B) {
        if (wiz.step == 3 && wiz.job && !wiz.job->done) {
          confirm(tr("w_cancel"), tr("w_cancel_s"),
                  {{tr("yes"), [this] { wiz.job->cancel = true; modals.pop_back(); }},
                   {tr("no"), [this] { modals.pop_back(); }}});
        } else if (wiz.step == 0 || wiz.step == 4 || wiz.step == 3) {
          go(Screen::Home, false);
        } else {
          wiz.step = wiz.step == 2 ? 0 : wiz.step - 1;
          wiz.t0 = now();
          foc.clear();
          audio::play("back");
        }
        return;
      }
      break;
  }
  if (a == Act::Up || a == Act::Down || a == Act::Left || a == Act::Right) {
    if ((a == Act::Left || a == Act::Right) && cur && cur->adjustable && cur->adj) {
      cur->adj(a == Act::Left ? -1 : 1);
      return;
    }
    navigate(a);
    return;
  }
  if (a == Act::X && cur && cur->reset) {
    cur->reset();
    audio::play("tick");
    return;
  }
  if (a == Act::A && cur && cur->act) {
    pressed[foc] = now();
    auto fn = cur->act;  // may rebuild widgets
    fn();
    return;
  }
  if (a == Act::A) nudge(foc);
}

void App::handle_mouse(const SDL_Event& e) {
  if (launching.active) return;
  float px = 0, py = 0;
  if (e.type == SDL_EVENT_MOUSE_MOTION) px = e.motion.x, py = e.motion.y;
  else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) px = e.button.x, py = e.button.y;
  else if (e.type == SDL_EVENT_MOUSE_WHEEL) px = e.wheel.mouse_x, py = e.wheel.mouse_y;
  float dpr = SDL_GetWindowPixelDensity(win);
  V2 l = g.to_logical(px * dpr, py * dpr);
  mx = l.x, my = l.y;
  bool modal = !modals.empty();
  const Widget* hit = nullptr;
  for (auto it = live.rbegin(); it != live.rend(); ++it) {
    if (modal && it->zone != Zone::Mdl && it->zone != Zone::Top) continue;
    if (it->r.contains(l.x, l.y)) {
      hit = &*it;
      break;
    }
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION) {
    if (hit && hit->zone != Zone::Top && hit->id != foc && listen_bind < 0) set_focus(hit->id, hit->zone);
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    if (!modal) on_action(e.wheel.y > 0 ? Act::Up : Act::Down);
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT) {
    if (modal && modals.back().kind == Modal::Tester) close_tester();  // the mouse always leaves the tester
    else on_action(Act::B);
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && hit) {
    dirty = true;
    if (hit->zone != Zone::Top) {
      foc = hit->id;
      foc_zone = hit->zone;
    }
    pressed[hit->id] = now();
    if (hit->click_x && hit->adjustable) {
      hit->click_x((l.x - hit->r.x) / std::max(1.f, hit->r.w) < .72f ? 0.f : 1.f);
      audio::play("tick");
      return;
    }
    if (hit->act) {
      if (hit->zone != Zone::Top) audio::play("ok");
      auto fn = hit->act;
      fn();
    }
  }
}

void App::fit_window() {
  LauncherSettings& L = store().launcher;
  SDL_DisplayID d = SDL_GetDisplayForWindow(win);
  SDL_Rect usable{0, 0, 1920, 1040};
  SDL_GetDisplayUsableBounds(d, &usable);
  int w = L.win_w, h = L.win_h;
  if (w < 640 || h < 360) {
    float scale = SDL_GetDisplayContentScale(d);
    float ppi = scale > 0 ? scale * 96.f : 0;
    w = ppi > 0 ? (int)std::lround(15.08f * ppi) : 1920;
    if (ppi > 0 && ppi < 120) w = std::max(w, 1600);  // EDID-less 96 dpi screens: aim at a 17.3" laptop-like size
    h = w * 9 / 16;
  }
  // the window size is in screen coordinates; usable bounds too
  if (w > usable.w || h > usable.h - 40) {
    float k = std::min(usable.w / (float)w, (usable.h - 40) / (float)h);
    w = (int)(w * k);
    h = (int)(h * k);
  }
  SDL_SetWindowSize(win, w, h);
  SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED_DISPLAY(d), SDL_WINDOWPOS_CENTERED_DISPLAY(d));
  SDL_SetWindowAspectRatio(win, 16.f / 9.f, 16.f / 9.f);
  std::string mode = getenv_str("RECOMPLAUNCHER_MODE");
  if (L.fullscreen || mode == "bigpicture") SDL_SetWindowFullscreen(win, true);
}

void App::poll_launch() {
  if (!launching.active) return;
  int code = 0;
  if (process_running(launching.proc, &code)) return;
  close_spawned(launching.proc);
  GameState& s = store().st(launching.game);
  s.last_session = now_unix();
  s.playtime += s.last_session - launching.started;
  read_back_recomp_config(launching.game);
  store().save_games();
  launching.active = false;
  SDL_RestoreWindow(win);
  SDL_RaiseWindow(win);
  dirty = true;
  if (code != 0 && s.last_session - launching.started < 20) {
    std::string logp = launching.log;
    confirm(tr("e_gamefail"), trf("e_gamefail_t", {{"c", std::to_string(code)}}),
            {{tr("ad_logs"), [this, logp] { open_in_explorer(u8path(logp).parent_path()); modals.pop_back(); }},
             {tr("close"), [this] { modals.pop_back(); }}});
  } else {
    toast(tr("t_session") + " · " + human_duration(s.last_session - launching.started));
  }
}

void App::launch_game(GameId gid) {
  if (game_status(gid) != GameStatus::Ready) {
    start_wizard(false);
    return;
  }
  if (exe_running(recomp().exe(gid))) {  // a second instance would share saves and p2_config.ini
    confirm(tr("e_already"), tr("e_already_t"), {{tr("ok"), [this] { modals.pop_back(); }}});
    return;
  }
  const GameState& s = store().st(gid);
  if (!exe_matches_variant(gid, u8path(s.cur()->dir))) {  // one exe per game: it was built for another variant's EBOOT
    confirm(tr("ad_recomp"), tr("vf_code") + ".\n" + trf("q_recomp", {{"g", th[(int)gid].name}}),
            {{tr("yes"), [this, gid] { modals.pop_back(); game = gid; start_wizard(true); }},
             {tr("no"), [this] { modals.pop_back(); }}});
    return;
  }
  apply_recomp_config(gid);
  {  // automatic save backup: each launch (0) or once a day (1)
    int mode = store().cfg(gid).get("l_backup_mode");
    fs::path dir = paths().backups() / gid_str(gid);
    bool due = mode == 0;
    if (mode == 1) {
      due = true;
      std::error_code ec;
      for (auto& e : fs::directory_iterator(dir, ec)) {
        auto age = fs::file_time_type::clock::now() - fs::last_write_time(e.path(), ec);
        if (age < std::chrono::hours(24)) due = false;
      }
    }
    std::error_code ec;
    if (due && !list_saves(u8path(s.cur()->dir)).empty()) backup_saves(gid, u8path(s.cur()->dir), nullptr);
  }
  std::time_t t = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
  launching.log = pathstr(paths().logs() / (std::string(gid_str(gid)) + "-" + stamp + ".log"));
  launching.proc = spawn_logged(game_command(gid, u8path(s.cur()->dir)), game_env(gid), u8path(launching.log));
  if (!launching.proc.handle) {
    toast(tr("e_gamefail"));
    audio::play("err");
    return;
  }
  launching.active = true;
  launching.game = gid;
  launching.t0 = now();
  launching.started = now_unix();
  audio::play("launch");
  dirty = true;
}

// --- main loop --------------------------------------------------------------------------

int App::shots(SDL_Window* w, SDL_Renderer* r, const std::string& dir) {
  win = w;
  g.r = r;
  text::init(r);
  in.init();
  audio::init();
  audio::set_enabled(false);
  clock().reduced = false;
  th[0] = load_theme("theme_is");
  th[1] = load_theme("theme_ep");
  SDL_SetWindowSize(win, 1280, 720);
  g.begin(win);
  refresh_art(GameId::IS);
  refresh_art(GameId::EP);
  game = GameId::IS;
  seam.snap(0.f);
  clock().now = 100000;
  enter_t0 = clock().now;
  auto settle = [&](int ms) {
    for (int t = 0; t < ms; t += 16) {
      clock().now += 16;
      frame();
    }
  };
  auto shot = [&](const char* name) {
    clock().now += 16;
    shot_path = dir + "/" + name + ".bmp";
    frame();
    cli_out(std::string("shot ") + name);
  };
  settle(2500);
  shot("launcher-accueil-is");
  switch_game(GameId::EP);
  settle(330);
  shot("launcher-transition");
  settle(2500);
  shot("launcher-accueil-ep");
  open_hub(0);
  settle(1500);
  shot("launcher-hub");
  open_hub(1);
  settle(1500);
  shot("launcher-traductions");
  open_hub(2);
  settle(1500);
  shot("launcher-graphismes");
  open_hub(6);
  settle(1500);
  shot("launcher-avance");
  switch_game(GameId::IS);
  settle(1500);
  start_wizard(false);
  settle(1500);
  shot("launcher-assistant");
  wiz.patch_id = "is-fr";
  wiz.step = 3;
  wiz.job = std::make_shared<PrepareJob>();
  wiz.job->step = 3;
  wiz.job->step_progress = .55;
  wiz.job->funcs_done = 9412;
  wiz.job->funcs_total = 15876;
  wiz.job->started_ms = now_ms() - 300000;
  settle(1500);
  shot("launcher-preparation");
  return 0;
}

int App::run(SDL_Window* w, SDL_Renderer* r) {
  win = w;
  g.r = r;
  SDL_SetRenderVSync(r, 1);
  text::init(r);
  in.init();
  audio::init();
  LauncherSettings& L = store().launcher;
  audio::set_volume(L.ui_volume / 10.f);
  audio::set_enabled(L.sounds);
  apply_motion_setting();
  th[0] = load_theme("theme_is");
  th[1] = load_theme("theme_ep");
  g.begin(win);
  refresh_art(GameId::IS);
  refresh_art(GameId::EP);
  if (L.check_updates && !paths().recomplauncher) {
    update_job = std::make_shared<UpdateJob>();
    start_update_check(update_job, false);
  }
  for (GameId gg : {GameId::IS, GameId::EP})
    if (variant_outdated(gg)) toast(trf("t_patchupd", {{"g", th[(int)gg].name}}));
  game = L.last_game == "ep" ? GameId::EP : GameId::IS;
  seam.snap(game == GameId::EP ? 1.f : 0.f);
  fit_window();
  SDL_ShowWindow(win);
  enter_t0 = clock().now = (double)SDL_GetTicks();
  float last_k = 0;
  double last_ambient = 0;
  std::vector<Act> acts;
  while (!quit) {
    SDL_Event e;
    bool anim = clock().busy || in.repeating() || dirty;
    bool ambient = !reduced() && !launching.active && (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS);
    int timeout = anim ? 0 : ambient ? std::max(0, 33 - int(SDL_GetTicks() - last_ambient)) : launching.active ? 250 : 1000;
    bool got = timeout == 0 ? SDL_PollEvent(&e) : SDL_WaitEventTimeout(&e, timeout);
    clock().now = (double)SDL_GetTicks();
    acts.clear();
    while (got) {
      std::string t;
      switch (e.type) {
        case SDL_EVENT_QUIT: quit = true; break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
          in.handle(e, acts, now(), &t);
          dirty = true;
          break;
        case SDL_EVENT_DROP_FILE:
          if (e.drop.data && screen == Screen::Wizard && wiz.step == 0) {
            wiz.image = e.drop.data;
            wiz.step = 1;
            wiz.t0 = now();
            wiz.detect.reset();
            dirty = true;
          }
          break;
        case SDL_EVENT_KEY_DOWN:
          if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
            L.fullscreen = !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN);
            SDL_SetWindowFullscreen(win, L.fullscreen);
            dirty = true;
            break;
          }
          [[fallthrough]];
        default:
          if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
              e.type == SDL_EVENT_MOUSE_WHEEL) {
            handle_mouse(e);
          } else if (in.handle(e, acts, now(), &t)) {
            dirty = true;
            if (!t.empty()) toast(t);
          }
      }
      got = SDL_PollEvent(&e);
    }
    in.tick(acts, now());
    {
      int kind;
      std::string picked;
      while (take_pick(kind, picked)) {
        dirty = true;
        if (kind == 1 && screen == Screen::Wizard) {
          wiz.image = picked;
          wiz.step = 1;
          wiz.t0 = now();
          wiz.detect.reset();
          foc.clear();
        } else if (kind == 2) {
          const Variant* v = store().st(game).cur();
          if (!v) continue;
          int skipped = 0;
          int n = import_psp_saves(game, u8path(picked), u8path(v->dir), &skipped);
          toast(trf("t_import", {{"n", std::to_string(n)}, {"s", std::to_string(skipped)}}));
        } else if (kind == 3) {
          RecompInfo r = locate_recomp(picked);
          if (r.ok()) {
            recomp() = r;
            store().launcher.recomp_dir = picked;
            store().save_launcher();
            adopt_existing_variants(GameId::IS);
            adopt_existing_variants(GameId::EP);
            toast("Recomp " + r.version);
          } else {
            toast(tr("e_norecomp"));
          }
        }
      }
    }
    if (in.listening && in.captured >= 0 && listen_bind >= 0) {
      GameSettings& s = store().cfg(game);
      std::string key = "bind_pad_" + std::to_string(listen_bind);
      int old = s.get(key);
      for (int i = 0; i < 16; ++i)  // swap if the button was used by another action
        if (i != listen_bind && s.get("bind_pad_" + std::to_string(i)) == in.captured)
          s.set("bind_pad_" + std::to_string(i), old);
      s.set(key, in.captured);
      store().save_games();
      in.listening = false;
      in.captured = -1;
      listen_bind = -1;
      toast(tr("t_mapped"));
      audio::play("ok");
      dirty = true;
    } else if (listen_bind >= 0 && now() - listen_t0 > 5000) {
      listen_bind = -1;
      in.listening = false;
      dirty = true;
    }
    for (Act a : acts) on_action(a);
    poll_launch();
    poll_verify();
    poll_updates();
    if (g.k != last_k) {
      text::clear_cache();
      last_k = g.k;
    }
    bool ambient_due = ambient && now() - last_ambient >= 33;
    if (dirty || clock().busy || ambient_due) {
      clock().busy = false;
      dirty = false;
      frame();
      if (ambient_due || !clock().busy) last_ambient = now();
    }
  }
  int ww, hh;
  SDL_GetWindowSize(win, &ww, &hh);
  if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) {
    L.win_w = ww;
    L.win_h = hh;
  }
  persist();
  audio::shutdown();
  text::shutdown();
  return 0;
}

void App::poll_verify() {
  if (!verify || !verify->done) return;
  auto job = verify;
  verify.reset();
  const VerifyResult& r = job->result;
  if (r.problems.empty()) {
    audio::play("done");
    toast(trf(r.adopted ? "t_verify_new" : "t_verify", {{"n", std::to_string(r.files)}}));
    return;
  }
  audio::play("err");
  std::string text;
  for (size_t i = 0; i < r.problems.size() && i < 6; ++i)
    text += "• " + trf(r.problems[i].first, {{"f", r.problems[i].second}}) + "\n";
  if (r.problems.size() > 6) text += "…\n";
  text += r.code_mismatch && r.problems.size() == 1 ? tr("vf_fix_code") : tr("vf_fix");
  std::vector<ModalButton> b;
  if (r.code_mismatch && r.problems.size() == 1)
    b.push_back({tr("ad_recomp"), [this] { modals.pop_back(); start_wizard(true); }});
  else
    b.push_back({tr("ad_iso"), [this] { modals.pop_back(); start_wizard(false); }});
  b.push_back({tr("ok"), [this] { modals.pop_back(); }});
  confirm(tr("ad_verify"), text, b);
}

void App::poll_updates() {
  if (!update_job || !update_job->done) return;
  updates = update_job->found;
  update_job.reset();
  for (auto& u : updates) toast(trf("t_update", {{"w", tr(u.what == "recomp" ? "u_recomp" : "u_launcher")}, {"v", u.latest}}));
}

}  // namespace p2::ui
