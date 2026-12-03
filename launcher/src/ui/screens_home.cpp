// Home: the two games side by side in slanted panels (UI-SPEC §4-5).
#include <ctime>

#include "catalogue.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "ui/app.h"
#include "ui/audio.h"
#include "ui/text.h"

namespace p2::ui {

using namespace text;

static std::string when(int64_t t) {
  if (t <= 0) return tr("never");
  int64_t n = now_unix();
  if (n - t < 90) return tr("now");
  std::time_t tt = (std::time_t)t, nn = (std::time_t)n;
  std::tm a = *std::localtime(&tt), b = *std::localtime(&nn);
  char hm[16];
  std::strftime(hm, sizeof hm, "%H:%M", &a);
  if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) return hm;
  if (a.tm_year == b.tm_year && a.tm_yday + 1 == b.tm_yday) return tr("yday") + " · " + hm;
  char d[32];
  std::strftime(d, sizeof d, i18n_lang() == "en" ? "%m/%d/%Y" : "%d/%m/%Y", &a);
  return d;
}

std::string res_label(int scale) {
  static const char* r[] = {"272p", "272p", "544p", "816p", "1088p"};
  return r[std::clamp(scale, 0, 4)];
}
std::string hz_label(int mode) {
  static const char* r[] = {"30 Hz", "60 Hz", "120 Hz", "∞ Hz"};
  return r[std::clamp(mode, 0, 3)];
}
std::string backend_label(int b) {
  static const char* r[] = {"", "D3D11", "Vulkan", "D3D12"};
  return b == 0 ? tr("v_soft") : r[std::clamp(b, 0, 3)];
}

void App::draw_home() {
  float s = seam.value();
  auto L = [&](float a, float b) { return a + (b - a) * s; };
  std::vector<V2> pis = {{0, 0}, {L(1010, 374), 0}, {L(890, 254), H}, {0, H}};
  std::vector<V2> pep = {{L(1026, 390), 0}, {W, 0}, {W, H}, {L(906, 270), H}};
  g.fill_poly_tex(pis, th[0].bg);
  g.fill_poly_tex(pep, th[1].bg);
  // ambient stars (each in its own panel area)
  stars_decor(1, {40, 60, L(840, 220), 600}, th[0].c2);
  stars_decor(2, {L(930, 300), 60, L(330, 940), 600}, th[1].c2);
  // seam (white, 4 px, slanted -9.46°) with a glow while moving
  float xt = L(1016, 380), xb = L(896, 260);
  double sp = prog(switch_t0, 650);
  if (sp < 1 && !reduced()) {
    float glow = (float)std::sin(sp * 3.14159) * .55f;
    g.fill_poly_grad({{xt - 60, -20}, {xt + 64, -20}, {xb + 64, H + 20}, {xb - 60, H + 20}},
                     {with_a({255, 255, 255, 255}, 0), with_a({255, 255, 255, 255}, 0), with_a({255, 255, 255, 255}, 0),
                      with_a({255, 255, 255, 255}, 0)});
    g.fill_poly({{xt - 14, -20}, {xt + 18, -20}, {xb + 18, H + 20}, {xb - 14, H + 20}}, with_a({255, 255, 255, 255}, glow * .5f));
  }
  g.fill_poly({{xt, -20}, {xt + 4, -20}, {xb + 4, H + 20}, {xb, H + 20}}, {255, 255, 255, 255});

  // --- active panel content ---

  bool is = game == GameId::IS;
  double t0 = std::max(switch_t0, enter_t0);
  double pc = prog(t0, 550, 160);
  float slide = (is ? -90.f : 90.f) * (1 - (float)eo(pc));
  float fade = (float)prog(t0, 320, 160);
  g.offset = {slide, 0};
  g.alpha = fade;
  float pcx = is ? 56 : W - 56 - 820;  // content block (820 wide)
  logo(is ? pcx : pcx + 820, 70, 640, game, t0, true, is ? 0 : 2);
  g.alpha = 1;
  g.offset = {};

  const GameState& st = store().st(game);
  bool ready = game_status(game) == GameStatus::Ready;
  std::string pre = std::string("home_") + gid_str(game) + "_";
  float mx0 = is ? pcx : pcx + 820 - 440;
  float cardx = is ? pcx + 440 + 34 : pcx;
  float y = 282;
  struct Item {
    std::string id, label, sub;
    std::function<void()> fn;
  };
  GameId gid = game;
  std::vector<Item> items;
  if (ready) {
    items.push_back({pre + "play", tr("play"), tr("play_s"), [this, gid] { launch_game(gid); }});
  } else {
    items.push_back({pre + "play", tr("prep"), tr("prep_s"), [this] {
                       if (paths().recomplauncher) {
                         confirm(tr("q_rlwiz"), tr("q_rlwiz_t"), {{tr("ok"), [this] { modals.pop_back(); }}});
                       } else {
                         start_wizard(false);
                       }
                     }});
  }
  items.push_back({pre + "game", tr("m_game"), tr("m_game_s"), [this] { open_hub(2); }});
  items.push_back({pre + "patch", tr("m_patch"), tr("m_patch_s"), [this] { open_hub(1); }});
  items.push_back({pre + "set", tr("m_set"), tr("m_set_s"), [this] { open_settings(); }});
  items.push_back({pre + "quit", tr("m_quit"), tr("m_quit_s"), [this] {
                     confirm(tr("m_quit"), tr("q_quit"),
                             {{tr("yes"), [this] { quit = true; }}, {tr("no"), [this] { modals.pop_back(); }}});
                   }});
  for (size_t i = 0; i < items.size(); ++i) {
    double p = prog(t0, 500, 200 + 45 * i);
    float a = (float)std::min(1.0, prog(t0, 400, 200 + 45 * i));
    g.offset = {-50 * (1 - (float)eo(p)), 0};
    float h = button(items[i].id, items[i].label, items[i].sub, mx0, y, i == 0 ? 1 : 0, Zone::Home, items[i].fn, 0, a);
    g.offset = {};
    y += h + (i == 0 ? 14 : 2);
  }
  if (foc.empty() || foc.rfind(pre, 0) != 0) {
    if (foc.rfind("home_", 0) == 0 || foc.empty()) foc = pre + "play", foc_zone = Zone::Home;
  }

  // --- status card ---
  {
    g.offset = {slide * .6f, 0};
    g.alpha = fade;
    float cw = 346, cy = 262, ch = 310;
    float c = 26;
    g.fill_poly({{cardx, cy}, {cardx + cw - c, cy}, {cardx + cw, cy + c}, {cardx + cw, cy + ch}, {cardx + c, cy + ch}, {cardx, cy + ch - c}},
                {8, 8, 8, 219});
    paper_tag(cardx + 22, cy + 18, ready, -3);
    if (SDL_Texture* icon = th[(int)game].icon) {  // official ICON0 from the user's disc, framed like a sticker
      float iw = 118, ih = iw * 80 / 144, ix = cardx + cw - 24 - iw, iy = cy + 14;
      g.rect(ix - 3 + 4, iy - 3 + 4, iw + 6, ih + 6, th[(int)game].c);
      g.rect(ix - 3, iy - 3, iw + 6, ih + 6, {255, 255, 255, 255});
      g.texture(icon, ix, iy, iw, ih, {255, 255, 255, 255});
    }
    const Variant* v = st.cur();
    std::vector<std::pair<std::string, std::string>> dl;
    dl.push_back({tr("s_lang"), v ? patch_label(v->patch) : "—"});
    std::string iso = st.disc_id.empty() ? tr("s_noiso") : st.disc_id + " · " + region_name(st.disc_id);
    dl.push_back({"ISO", iso});
    dl.push_back({"Recomp", recomp().ok() ? recomp().version : tr("e_norecomp_s")});
    dl.push_back({tr("s_last"), when(st.last_session)});
    dl.push_back({tr("s_time"), human_duration(st.playtime)});
    float yy = cy + (th[(int)game].icon ? 94 : 80);
    for (auto& [k, val] : dl) {
      draw(g, BC_SB, 16, k, cardx + 24, yy, {169, 169, 169, 255});
      float hh = draw_wrapped(g, BARLOW_SB, 17, val, cardx + 130, yy - 1, cw - 150, {255, 255, 255, 255}, 21, 2);
      yy += std::max(30.f, hh + 8);
    }
    // tags
    const GameSettings& gs = store().cfg(game);
    std::vector<std::string> tags = {v ? patch_label(v->patch, false) : "—", res_label(gs.get("internal_scale")),
                                     hz_label(gs.get("framerate_mode")), backend_label(gs.get("gpu_backend"))};
    float tx = cardx + 24;
    yy = std::max(yy + 4, cy + ch - 46);
    for (size_t i = 0; i < tags.size(); ++i) {
      float tw = width(g, BC_B, 15, tags[i]) + 20;
      if (i == 0) g.rect(tx, yy, tw, 26, {255, 255, 255, 255});
      else g.rect_outline(tx, yy, tw, 26, 2, {255, 255, 255, 255});
      draw(g, BC_B, 15, tags[i], tx + 10, yy + 4, i == 0 ? Col{0, 0, 0, 255} : Col{255, 255, 255, 255});
      tx += tw + 6;
    }
    if (!ready) {
      draw_wrapped(g, BARLOW_M, 15, st.disc_id.empty() ? tr("s_need") : tr("s_needbuild"), cardx + 24, cy + ch + 10, cw - 30,
                   {207, 207, 207, 255}, 19, 3);
    }
    g.alpha = 1;
    g.offset = {};
  }

  // --- peek of the other game ---
  {
    GameId o = other(game);
    Theme& ot = th[(int)o];
    float a = (float)prog(switch_t0, 300, 350);
    g.alpha = a;
    float px = is ? W - 40 - 200 : 40;
    float top = 86, bot = H - 74;
    // vertical name, rotated -90°, read bottom to top
    std::string name = o == GameId::IS ? "INNOCENT SIN" : "ETERNAL PUNISHMENT";
    float nsize = 46;
    Tex nt = get(g, ANTON, nsize, name);
    float scale = std::min(1.f, (bot - top - 90) / std::max(1.f, nt.w));
    float w = nt.w * scale, hh = nt.h * scale;
    float cx = is ? W - 40 - hh / 2 - 10 : 40 + hh / 2 + 34;
    float cyy = top + 20 + w / 2;
    g.texture(nt.t, cx - w / 2 + 4, cyy - hh / 2 + 4, w, hh, ot.fgi, -90);
    g.texture(nt.t, cx - w / 2, cyy - hh / 2, w, hh, ot.fg, -90);
    Tex pt = get(g, BC_B, 18, "PERSONA 2");
    float pcx2 = is ? cx - hh / 2 - 14 : cx + hh / 2 + 14;
    g.texture(pt.t, pcx2 - pt.w / 2, top + 20 + w - pt.w / 2 - pt.h / 2, pt.w, pt.h, ot.fg, -90);
    // state tag at the bottom
    Theme saved = th[(int)game];
    GameId cur = game;
    game = o;
    paper_tag(is ? W - 40 - 150 : 40, bot - 46, game_status(o) == GameStatus::Ready, is ? 3 : -3, .8f);
    game = cur;
    (void)saved;
    g.alpha = 1;
    reg({"peek", {px, top, 200, bot - top}, Zone::Top, false, false, [this, o] { switch_game(o); }});
  }

  top_bar(true);
  help = {{Act::Left, tr("switch"), Act::None}, {Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::Start, tr("opt")}};
}

}  // namespace p2::ui
