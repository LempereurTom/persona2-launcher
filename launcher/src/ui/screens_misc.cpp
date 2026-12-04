// Launcher settings, dialogs, controller tester, launch overlay.
#include "catalogue.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "ui/app.h"
#include "ui/audio.h"
#include "ui/text.h"

namespace p2::ui {

using namespace text;
void pick_folder(int kind);

std::vector<Row> App::settings_rows() {
  std::vector<Row> rows;
  LauncherSettings& L = store().launcher;
  auto choice = [&](const std::string& id, const std::string& label, const std::string& desc, int cur,
                    std::vector<std::string> opts, std::function<void(int)> set) {
    Row r;
    r.kind = Row::Choice;
    r.id = id;
    r.label = tr(label);
    r.desc = desc.empty() ? "" : tr(desc);
    r.cur = cur;
    r.n = (int)opts.size();
    r.value = opts[std::clamp(cur, 0, (int)opts.size() - 1)];
    int n = (int)opts.size();
    r.adjust = [cur, n, set](int d) {
      set(((cur + d) % n + n) % n);
      audio::play("tick");
    };
    return r;
  };
  rows.push_back(choice("l_lang", "l_lang", "d_lang", i18n_index(), kLangNames, [this](int i) {
    store().launcher.lang = kLangs[i];
    i18n_set(kLangs[i]);
    store().save_launcher();
    dirty = true;
  }));
  rows.push_back(choice("l_glyph", "l_glyph", "d_glyph", L.glyphs, {tr("v_auto"), "Xbox", "PlayStation", "Nintendo"},
                        [](int i) { store().launcher.glyphs = i; store().save_launcher(); }));
  rows.push_back(choice("l_motion", "l_motion", "d_motion", L.motion, {tr("v_sys"), tr("v_reduced"), tr("v_fullm")},
                        [this](int i) {
                          store().launcher.motion = i;
                          apply_motion_setting();
                          store().save_launcher();
                        }));
  {
    Row r;
    r.kind = Row::Toggle;
    r.id = "l_sound";
    r.label = tr("l_sound");
    r.desc = tr("d_sound");
    r.on = L.sounds;
    r.adjust = [](int) {
      auto& l = store().launcher;
      l.sounds = !l.sounds;
      audio::set_enabled(l.sounds);
      audio::play("tog");
      store().save_launcher();
    };
    rows.push_back(r);
  }
  {
    Row r;
    r.kind = Row::Slider;
    r.id = "l_uivol";
    r.label = tr("l_uivol");
    r.n = 10;
    r.cur = L.ui_volume;
    r.value = std::to_string(L.ui_volume * 10);
    r.adjust = [this](int d) {
      auto& l = store().launcher;
      int nv = l.ui_volume + d;
      if (nv < 0 || nv > 10) return nudge("l_uivol");
      l.ui_volume = nv;
      audio::set_volume(nv / 10.f);
      audio::play("tick");
      store().save_launcher();
    };
    rows.push_back(r);
  }
  if (paths().recomplauncher) {
    Row r;
    r.kind = Row::Info;
    r.id = "l_upd";
    r.label = tr("l_updrl");
    r.value = tr("v_rl");
    r.desc = tr("d_updrl");
    rows.push_back(r);
  } else {
    Row r;
    r.kind = Row::Toggle;
    r.id = "l_upd";
    r.label = tr("l_upd");
    r.desc = tr("d_upd");
    r.on = L.check_updates;
    r.adjust = [](int) {
      auto& l = store().launcher;
      l.check_updates = !l.check_updates;
      audio::play("tog");
      store().save_launcher();
    };
    rows.push_back(r);
    for (auto& u : updates) {
      Row ur;
      ur.kind = Row::Action;
      ur.id = "l_upd_" + u.what;
      ur.label = trf("u_avail", {{"w", tr(u.what == "recomp" ? "u_recomp" : "u_launcher")}});
      ur.value = u.current + " → " + u.latest;
      ur.desc = trf("d_avail", {{"u", u.url}});
      std::string url = u.url;
      ur.act = [url] { open_url(url); };
      rows.push_back(ur);
    }
  }
  {
    Row r;
    r.kind = Row::Action;
    r.id = "l_recomp";
    r.label = tr("l_recomp");
    r.value = recomp().ok() ? recomp().version : tr("e_norecomp_s");
    r.desc = recomp().ok() ? pathstr(recomp().root) : tr("e_norecomp");
    r.act = [] { pick_folder(3); };
    rows.push_back(r);
  }
  {
    Row r;
    r.kind = Row::Action;
    r.id = "l_data";
    r.label = tr("l_data");
    r.desc = pathstr(paths().data);
    r.act = [] { open_in_explorer(paths().data); };
    rows.push_back(r);
  }
  {
    Row r;
    r.kind = Row::Action;
    r.id = "l_credits";
    r.label = tr("l_credits");
    r.desc = tr("d_credits");
    r.act = [this] {
      Modal m;
      m.kind = Modal::Credits;
      m.title = tr("l_credits");
      m.t0 = now();
      m.buttons = {{tr("close"), [this] { modals.pop_back(); }}};
      saved_focus["modal_ret"] = foc;
      modals.push_back(m);
      foc = "mdl_0";
      foc_zone = Zone::Mdl;
    };
    rows.push_back(r);
  }
  {
    Row r;
    r.kind = Row::Info;
    r.id = "l_ver";
    r.label = tr("l_ver");
    r.value = std::string("P2Launcher ") + P2L_VERSION;
    r.desc = tr("d_ver");
    rows.push_back(r);
  }
  return rows;
}

void App::draw_settings() {
  Theme& t = T();
  g.fill_poly_tex({{0, 0}, {W, 0}, {W, H}, {0, H}}, t.bg);
  g.rect(0, 0, W, H, {0, 0, 0, 90});
  stars_decor(11, {1080, 60, 180, 560}, t.c2);
  Col sh = t.c;
  std::string title = tr("m_set");
  ddraw(g, title, 66, 210, 26, {255, 255, 255, 255}, 0, 0, &sh, {5, 5});
  draw(g, BARLOW_SB, 17, tr("l_sub"), 212, 98, {255, 255, 255, 230});
  float px = 200, py = 124, pw = 856, ph = 524, c = 28;
  g.fill_poly({{px + c, py}, {px + pw, py}, {px + pw, py + ph - c}, {px + pw - c, py + ph}, {px, py + ph}, {px, py + c}},
              {255, 255, 255, 255});
  float dsy = py + ph - 66;
  std::vector<Row> rows = settings_rows();
  draw_rows("settings", rows, {px + 20, py + 24, pw - 40, dsy - 24 - (py + 24)}, Zone::Set, t.ink, false);
  std::string desc;
  bool adj = false;
  for (auto& r : rows)
    if (r.id == foc) {
      desc = r.desc;
      adj = r.kind == Row::Choice || r.kind == Row::Toggle || r.kind == Row::Slider;
    }
  g.fill_poly({{px, dsy}, {px + pw, dsy}, {px + pw, py + ph - c}, {px + pw - c, py + ph}, {px, py + ph}}, {11, 11, 12, 255});
  g.star(px + 30, dsy + 33, 18, 0, t.c2);
  draw_wrapped(g, BARLOW_M, 18, desc, px + 52, dsy + 10, pw - 90, {255, 255, 255, 255}, 23, 2);
  help = adj ? std::vector<HelpItem>{{Act::Left, tr("change")}, {Act::Up, tr("move")}, {Act::B, tr("back")}}
             : std::vector<HelpItem>{{Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::B, tr("back")}};
  top_bar(false);
}

void App::draw_modal(Modal& m, bool top) {
  Theme& t = T();
  float veil = (float)prog(m.t0, 200);
  g.rect(0, 0, W, H, {0, 0, 0, (uint8_t)(150 * veil)});
  float e = (float)bk(prog(m.t0, 350));
  float s = .85f + .15f * e;
  g.alpha = std::min(1.f, (float)prog(m.t0, 200) * 1.2f);
  if (m.kind == Modal::Tester) {
    float cx = W / 2, cy = H / 2 - 10;
    g.fill_poly({{cx - 360, cy - 210}, {cx + 360, cy - 210}, {cx + 340, cy + 210}, {cx - 380, cy + 210}}, {11, 11, 12, 245});
    ddraw(g, tr("k_test"), 40, cx - 330, cy - 196, {255, 255, 255, 255});
    draw(g, BC_SB, 17, in.pads.empty() ? tr("k_none") : in.pad_name, cx + 330, cy - 182, {170, 170, 170, 255}, 2);
    // silhouette
    Col body{60, 60, 64, 255}, on = t.c2, off{120, 120, 126, 255};
    g.fill_poly({{cx - 220, cy - 70}, {cx + 220, cy - 70}, {cx + 260, cy + 60}, {cx + 200, cy + 150}, {cx + 110, cy + 90},
                 {cx - 110, cy + 90}, {cx - 200, cy + 150}, {cx - 260, cy + 60}},
                body);
    auto b = [&](int i) { return in.btn[i]; };
    // face buttons (south, east, west, north)
    float fx = cx + 150, fy = cy - 5;
    g.circle(fx, fy + 34, 16, b(SDL_GAMEPAD_BUTTON_SOUTH) ? on : off);
    g.circle(fx + 34, fy, 16, b(SDL_GAMEPAD_BUTTON_EAST) ? on : off);
    g.circle(fx - 34, fy, 16, b(SDL_GAMEPAD_BUTTON_WEST) ? on : off);
    g.circle(fx, fy - 34, 16, b(SDL_GAMEPAD_BUTTON_NORTH) ? on : off);
    // d-pad
    float dx = cx - 150, dy = cy - 5;
    g.rect(dx - 12, dy - 44, 24, 30, b(SDL_GAMEPAD_BUTTON_DPAD_UP) ? on : off);
    g.rect(dx - 12, dy + 14, 24, 30, b(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? on : off);
    g.rect(dx - 44, dy - 12, 30, 24, b(SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? on : off);
    g.rect(dx + 14, dy - 12, 30, 24, b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? on : off);
    // shoulders, triggers, start/back
    g.skew_rect(cx - 230, cy - 100, 110, 22, b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? on : off);
    g.skew_rect(cx + 120, cy - 100, 110, 22, b(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? on : off);
    g.skew_rect(cx - 230, cy - 132, 110 * std::max(.08f, (in.axes[4] + 1) / 2 * 0 + std::max(0.f, in.axes[4])), 22, on);
    g.skew_rect(cx + 120, cy - 132, 110 * std::max(.08f, std::max(0.f, in.axes[5])), 22, on);
    g.skew_rect(cx - 50, cy - 30, 34, 16, b(SDL_GAMEPAD_BUTTON_BACK) ? on : off);
    g.skew_rect(cx + 16, cy - 30, 34, 16, b(SDL_GAMEPAD_BUTTON_START) ? on : off);
    // sticks
    for (int st = 0; st < 2; ++st) {
      float sx = cx + (st ? 70 : -70), sy = cy + 50;
      g.circle(sx, sy, 30, {40, 40, 44, 255});
      g.circle(sx + in.axes[st * 2] * 18, sy + in.axes[st * 2 + 1] * 18, 18,
               b(st ? SDL_GAMEPAD_BUTTON_RIGHT_STICK : SDL_GAMEPAD_BUTTON_LEFT_STICK) ? on : off);
    }
    // hold B to leave (900 ms) — Esc on the keyboard
    static double hold0 = -1;
    if (b(SDL_GAMEPAD_BUTTON_EAST)) {
      if (hold0 < 0) hold0 = now();
      double hp = (now() - hold0) / 900.0;
      clock().busy = true;
      g.ring(cx + 300, cy + 170, 22, 5, (float)std::min(1.0, hp), t.c2);
      if (hp >= 1) {
        hold0 = -1;
        modals.pop_back();
        foc = saved_focus["modal_ret"];
        foc_zone = Zone::Pan;
        audio::play("back");
        g.alpha = 1;
        return;
      }
    } else {
      hold0 = -1;
    }
    float gw;
    glyph(Act::B, cx - 330, cy + 170, &gw);
    draw(g, BC_B, 17, trf("tst_hold", {{"b", ""}}), cx - 330 + gw + 8, cy + 159, {255, 255, 255, 255});
    clock().busy = true;  // live
    g.alpha = 1;
    if (top) help = {{Act::B, tr("back")}};
    return;
  }
  float w = m.kind == Modal::Credits ? 760 : 620;
  float bodyh = 0;
  std::vector<std::pair<std::string, std::string>> credits;
  if (m.kind == Modal::Credits) {
    credits = {{tr("cr_recomp"), "Saumayd · Persona2-PSP-Recomp (MIT) · TeamGDB-Yakumo"},
               {tr("cr_isfr"), "Grimoire du Cœur (CC BY-NC-SA 4.0)"},
               {tr("cr_epen"), "sayucchin (eiowlta, Sayucchi, DarTisD)"},
               {tr("cr_epfr"), "Claude (AI) · CC BY-NC-SA 4.0"},
               {tr("cr_fonts"), "Anton, Barlow, Dela Gothic One, Noto Sans (SIL OFL 1.1)"},
               {tr("cr_pads"), "SDL3 (zlib) · SDL_GameControllerDB (zlib)"},
               {"CHD", "libchdr (BSD-3-Clause)"},
               {tr("cr_launcher"), "persona2-launcher (MIT)"}};
    bodyh = credits.size() * 44.f + 70;
  } else {
    // measure text height
    bodyh = std::max(40.f, (width(g, BARLOW_M, 18, m.text) / (w - 80) + 1) * 24.f);
  }
  float h = 70 + bodyh + 90;
  float x = W / 2 - w / 2 * s, y = H / 2 - h / 2 * s;
  float c = 24;
  auto sc = [&](V2 p) { return V2{W / 2 + (p.x - W / 2) * s, H / 2 + (p.y - H / 2) * s}; };
  float x0 = W / 2 - w / 2, y0 = H / 2 - h / 2;
  std::vector<V2> box = {{x0 + c, y0}, {x0 + w, y0}, {x0 + w, y0 + h - c}, {x0 + w - c, y0 + h}, {x0, y0 + h}, {x0, y0 + c}};
  std::vector<V2> shadow;
  for (auto& p : box) shadow.push_back(sc(p + V2{10, 10}));
  for (auto& p : box) p = sc(p);
  g.fill_poly(shadow, t.ink);
  g.fill_poly(box, {255, 255, 255, 255});
  (void)x;
  (void)y;
  if (s > .97f) {
    std::string title = m.title;
    for (auto& ch : title)
      if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    ddraw(g, title, 40, x0 + 40, y0 + 18, t.ink);
    float ty = y0 + 84;
    if (m.kind == Modal::Credits) {
      for (auto& [k, v] : credits) {
        draw(g, BC_SB, 16, k, x0 + 40, ty, {154, 154, 154, 255});
        draw(g, BARLOW_SB, 17, v, x0 + 40, ty + 18, {17, 17, 17, 255});
        ty += 44;
      }
      draw_wrapped(g, BARLOW_M, 14, tr("cr_legal"), x0 + 40, ty + 4, w - 80, {120, 120, 120, 255}, 18, 3);
    } else {
      draw_wrapped(g, BARLOW_M, 18, m.text, x0 + 40, ty, w - 80, {17, 17, 17, 255}, 24, 8);
    }
    float bx = x0 + 40, by = y0 + h - 70;
    for (size_t i = 0; i < m.buttons.size(); ++i) {
      std::string id = "mdl_" + std::to_string(i);
      auto fn = m.buttons[i].fn;
      if (top) {
        float bw = dwidth(g, m.buttons[i].label, 30) + 44;
        button(id, m.buttons[i].label, "", bx, by, 2, Zone::Mdl, fn);
        bx += bw + 24;
      }
    }
  }
  g.alpha = 1;
  if (top) help = {{Act::Left, tr("move")}, {Act::A, tr("select")}, {Act::B, tr("back")}};
}

void App::draw_launching() {
  Theme& t = th[(int)launching.game];
  double p = prog(launching.t0, 1100);
  float e = (float)io(p);
  float sk = 120;
  // sweep: a slanted plate in the game colour, then black
  float x = W + 200 - (W + 400) * e;
  g.fill_poly({{x + sk, 0}, {W + 400, 0}, {W + 400, H}, {x, H}}, t.c);
  g.fill_poly({{x + sk + 80, 0}, {W + 400, 0}, {W + 400, H}, {x + 80, H}}, {11, 11, 12, 245});
  double pt = prog(launching.t0, 600, 500);
  float te = (float)eo(pt);
  g.alpha = te;
  Col sh = t.c;
  ddraw(g, tr("launch"), 110, 120 + 40 * (1 - te), 230, {255, 255, 255, 255}, 0, 0, &sh, {7, 7});
  draw(g, BC_B, 30, std::string("PERSONA 2 · ") + t.subtitle, 124, 370, t.c2, 0, 0, 6);
  if (now() - launching.t0 > 2200) {
    g.star(140, 470, 30, reduced() ? 0 : (float)std::fmod(now() / 14000 * 360, 360), t.c2);
    draw(g, BARLOW_SB, 22, tr("running"), 180, 455, {255, 255, 255, 255});
    draw(g, BARLOW_M, 17, tr("anykey"), 180, 490, {170, 170, 170, 255});
    if (!reduced()) clock().busy = true;
  }
  g.alpha = 1;
  help.clear();
}

}  // namespace p2::ui
