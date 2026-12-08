// Game hub: one per game, own palette, independent settings (UI-SPEC §4).
#include "bootstrap.h"
#include "catalogue.h"
#include "i18n.h"
#include "paths.h"
#include "prepare.h"
#include "recomp.h"
#include "ui/app.h"
#include "ui/audio.h"
#include "ui/text.h"

namespace p2::ui {

using namespace text;

std::string res_label(int scale);
std::string hz_label(int mode);
std::string backend_label(int b);
void pick_folder(int kind);

static const char* kCats[7] = {"c_play", "c_patch", "c_gfx", "c_audio", "c_ctrl", "c_save", "c_adv"};
static const char* kCatDesc[7] = {"d_play", "m_patch_s", "dc_gfx", "dc_audio", "dc_ctrl", "dc_save", "dc_adv"};

std::string pad_button_name(int b) {
  static const char* names[] = {"A / ✕", "B / ○", "X / □", "Y / △", "Back", "Guide", "Start", "L3", "R3", "LB / L1",
                                "RB / R1", "↑", "↓", "←", "→"};
  if (b == -1) return "—";
  if (b >= 0 && b < 15) return names[b];
  if (b == 100) return "LT / L2";
  if (b == 101) return "RT / R2";
  static const char* sticks[] = {"L ←", "L →", "L ↑", "L ↓", "R ←", "R →", "R ↑", "R ↓"};
  if (b >= 102 && b <= 109) return sticks[b - 102];
  return "#" + std::to_string(b);
}

// Names of the "confirm" and "reset" buttons on the player's current device, for the d_remap hint.
static std::pair<std::string, std::string> remap_keys(Device d) {
  switch (d) {
    case Device::Keyboard: return {tr("k_enter"), "R"};
    case Device::PlayStation: return {"✕", "□"};
    case Device::Nintendo: return {"B", "Y"};
    default: return {"A", "X"};
  }
}
static Row choice_row(GameId g, const std::string& id, const std::string& label, const std::string& desc,
                      const std::string& key, std::vector<std::pair<int, std::string>> opts) {
  Row r;
  r.kind = Row::Choice;
  r.id = id;
  r.label = tr(label);
  r.desc = desc.empty() ? "" : tr(desc);
  int v = store().cfg(g).get(key);
  int idx = 0;
  for (size_t i = 0; i < opts.size(); ++i)
    if (opts[i].first == v) idx = (int)i;
  r.cur = idx;
  r.n = (int)opts.size();
  r.value = opts[idx].second;
  r.adjust = [g, key, opts, idx](int d) {
    int n = (int)opts.size();
    int ni = ((idx + d) % n + n) % n;
    store().cfg(g).set(key, opts[ni].first);
    store().save_games();
    audio::play("tick");
  };
  int def = default_game_settings(g).get(key);
  r.reset = [g, key, def] {
    store().cfg(g).set(key, def);
    store().save_games();
  };
  return r;
}

static Row toggle_row(GameId g, const std::string& id, const std::string& label, const std::string& desc,
                      const std::string& key) {
  Row r;
  r.kind = Row::Toggle;
  r.id = id;
  r.label = tr(label);
  r.desc = desc.empty() ? "" : tr(desc);
  r.on = store().cfg(g).get(key) != 0;
  r.adjust = [g, key](int) {
    auto& s = store().cfg(g);
    s.set(key, s.get(key) ? 0 : 1);
    store().save_games();
    audio::play("tog");
  };
  int def = default_game_settings(g).get(key);
  r.reset = [g, key, def] {
    store().cfg(g).set(key, def);
    store().save_games();
  };
  return r;
}

static Row action_row(const std::string& id, const std::string& label, const std::string& desc,
                      std::function<void()> fn, const std::string& value = "") {
  Row r;
  r.kind = Row::Action;
  r.id = id;
  r.label = tr(label);
  r.desc = desc.empty() ? "" : tr(desc);
  r.act = std::move(fn);
  r.value = value;
  return r;
}

static Row info_row(const std::string& id, const std::string& label, const std::string& value, const std::string& desc = "") {
  Row r;
  r.kind = Row::Info;
  r.id = id;
  r.label = label;
  r.value = value;
  r.desc = desc;
  return r;
}

static Row section_row(const std::string& id, const std::string& label) {
  Row r;
  r.kind = Row::Section;
  r.id = id;
  r.label = label;
  return r;
}

std::vector<Row> App::hub_rows(int c) {
  GameId g = game;
  std::string p = std::string(gid_str(g)) + "_";
  std::vector<Row> rows;
  GameState& st = store().st(g);
  const Variant* v = st.cur();
  fs::path gdir = v ? u8path(v->dir) : fs::path();
  switch (c) {
    case 2:  // graphics
      rows.push_back(choice_row(g, p + "g_backend", "g_backend", "d_backend", "gpu_backend",
                                {{1, "Direct3D 11"}, {3, "Direct3D 12"}, {2, "Vulkan"}, {0, tr("v_soft")}}));
      rows.push_back(choice_row(g, p + "g_res", "g_res", "d_res", "internal_scale",
                                {{1, "×1 · 480×272"}, {2, "×2 · 960×544"}, {3, "×3 · 1440×816"}, {4, "×4 · 1920×1088"}}));
      rows.push_back(choice_row(g, p + "g_win", "g_win", "d_win", "resolution_index",
                                {{0, "480×272"}, {1, "960×544"}, {2, "1280×720"}, {3, "1440×816"}, {4, "1920×1080"},
                                 {5, "2560×1440"}}));
      rows.push_back(choice_row(g, p + "g_disp", "g_disp", "d_disp", "fullscreen", {{0, tr("v_win")}, {1, tr("v_full")}}));
      rows.push_back(choice_row(g, p + "g_fps", "g_fps", "d_fps", "framerate_mode",
                                {{0, "30 Hz"}, {1, "60 Hz"}, {2, "120 Hz"}, {3, tr("v_unlim")}}));
      rows.push_back(choice_row(g, p + "g_fg", "g_fg", "d_fg", "frame_gen", {{0, tr("v_off")}, {1, "FSR 3"}, {2, tr("v_blend")}}));
      rows.push_back(toggle_row(g, p + "g_vsync", "g_vsync", "d_vsync", "vsync"));
      rows.push_back(choice_row(g, p + "g_scale", "g_scale", "d_scale", "scaling_mode",
                                {{0, tr("v_fit")}, {1, tr("v_int")}, {2, tr("v_stretch")}, {3, tr("v_crop")}}));
      rows.push_back(choice_row(g, p + "g_filter", "g_filter", "d_filter", "texture_filter",
                                {{0, tr("v_nearest")}, {1, tr("v_linear")}, {2, "FSR 1 · " + tr("v_balanced")},
                                 {3, "FSR 1 · " + tr("v_sharp")}, {4, "FSR 3 · " + tr("v_temporal")}}));
      rows.push_back(choice_row(g, p + "g_pp", "g_pp", "d_pp", "shader_preset",
                                {{0, tr("v_none")}, {1, "FXAA"}, {2, "Persona Vibrance"}, {3, "CRT"}, {4, "Bloom"},
                                 {5, "Cel Ink"}, {6, "LCD"}, {7, "Warm Film"}, {8, "CAS"}}));
      rows.push_back(choice_row(g, p + "g_xbrz", "g_xbrz", "d_xbrz", "xbrz_scale",
                                {{0, tr("v_off")}, {2, "xBRZ ×2"}, {3, "xBRZ ×3"}, {4, "xBRZ ×4"}, {5, "MMPX ×2"},
                                 {6, "Eagle ×2"}}));
      rows.push_back(toggle_row(g, p + "g_hd", "g_hd", "d_hd", "hd_textures"));
      rows.push_back(toggle_row(g, p + "g_hud", "g_hud", "d_hud", "show_fps_hud"));
      break;
    case 3: {  // audio
      Row r;
      r.kind = Row::Slider;
      r.id = p + "a_master";
      r.label = tr("a_master");
      r.desc = tr("d_vol");
      int vol = store().cfg(g).get("master_volume");
      r.n = 10;
      r.cur = vol / 10;
      r.value = std::to_string(vol);
      r.adjust = [g, vol, this, id = r.id](int d) {
        int nv = vol + d * 10;
        if (nv < 0 || nv > 100) {
          nudge(id);
          return;
        }
        store().cfg(g).set("master_volume", nv);
        store().save_games();
        audio::play("tick");
      };
      r.reset = [g] { store().cfg(g).set("master_volume", 100); store().save_games(); };
      rows.push_back(r);
      rows.push_back(toggle_row(g, p + "a_mute", "a_mute", "d_mute", "muted"));
      rows.push_back(choice_row(g, p + "a_quality", "a_quality", "d_quality", "audio_quality",
                                {{0, tr("v_std")}, {1, "Hi-Fi"}}));
      break;
    }
    case 4: {  // controls
      rows.push_back(info_row(p + "k_dev", tr("k_dev"), in.pads.empty() ? tr("k_none") : in.pad_name, tr("d_dev")));
      rows.push_back(action_row(p + "k_test", "k_test", "d_test", [this] {
        Modal m;
        m.kind = Modal::Tester;
        m.t0 = now();
        saved_focus["modal_ret"] = foc;
        modals.push_back(m);
        audio::play("ok");
      }));
      rows.push_back(choice_row(g, p + "k_prompt", "k_prompt", "d_prompt", "prompt_style",
                                {{0, tr("v_auto")}, {1, "PlayStation"}, {2, "Xbox"}, {3, "Switch"}, {4, "PSP"}}));
      rows.push_back(toggle_row(g, p + "k_hints", "k_hints", "d_hints", "show_control_hints"));
      rows.push_back(section_row(p + "k_maph", tr("k_maph")));
      for (int i = 0; i < 16; ++i) {
        Row r;
        r.kind = Row::Bind;
        r.id = p + "bind_" + std::to_string(i);
        r.label = tr("b_" + std::to_string(i));
        r.desc = trf("d_remap", {{"a", remap_keys(glyph_device()).first}, {"x", remap_keys(glyph_device()).second}});
        std::string key = "bind_pad_" + std::to_string(i);
        r.value = pad_button_name(store().cfg(g).get(key));
        r.act = [this, i] {
          listen_bind = i;
          listen_t0 = now();
          in.listening = true;
          in.captured = -1;
          audio::play("ok");
        };
        int def = default_game_settings(g).get(key);
        r.reset = [g, key, def, i] {
          auto& s = store().cfg(g);
          int old = s.get(key);
          for (int j = 0; j < 16; ++j)
            if (j != i && s.get("bind_pad_" + std::to_string(j)) == def) s.set("bind_pad_" + std::to_string(j), old);
          s.set(key, def);
          store().save_games();
        };
        rows.push_back(r);
      }
      break;
    }
    case 5: {  // saves
      rows.push_back(action_row(p + "sv_import", "sv_import", "d_import", [] { pick_folder(2); }));
      rows.push_back(action_row(p + "sv_backup", "sv_backup", "d_backup", [this, g, gdir] {
        if (gdir.empty()) return nudge(foc);
        std::string out;
        if (backup_saves(g, gdir, &out)) toast(tr("t_backup"));
        else nudge(foc);
      }));
      rows.push_back(choice_row(g, p + "sv_auto", "sv_auto", "d_auto", "l_backup_mode",
                                {{0, tr("v_each")}, {1, tr("v_daily")}, {2, tr("v_off")}}));
      rows.push_back(action_row(p + "sv_open", "sv_open", "d_open", [this, gdir] {
        if (gdir.empty()) return nudge(foc);
        open_in_explorer(saves_dir(gdir));
        toast(tr("t_open"));
      }));
      rows.push_back(section_row(p + "sv_slots", tr("sv_slots")));
      auto slots = gdir.empty() ? std::vector<SaveSlot>{} : list_saves(gdir);
      if (slots.empty()) rows.push_back(info_row(p + "slot_none", tr("empty"), ""));
      for (auto& s : slots) {
        std::time_t tt = (std::time_t)s.mtime;
        char d[32];
        std::strftime(d, sizeof d, "%d/%m/%Y %H:%M", std::localtime(&tt));
        rows.push_back(info_row(p + "slot_" + s.name, s.name, d));
      }
      break;
    }
    case 6: {  // advanced
      auto mins = [](int s) { return std::to_string(std::max(1, (s + 30) / 60)) + " min"; };
      if (v && variant_outdated(g)) {
        std::string pid = v->patch;
        Row r = action_row(p + "ad_patchupd", "ad_patchupd", "d_patchupd", [this, pid] { start_wizard(false, pid); });
        r.value = patch_label(pid, true);
        rows.push_back(std::move(r));
      }
      int lvl = std::clamp(store().cfg(g).get("l_optlevel"), 0, 2);
      {
        Row r = action_row(p + "ad_recomp", "ad_recomp", "d_recomp", [this] {
          confirm(tr("ad_recomp"), trf("q_recomp", {{"g", th[(int)game].name}}),
                  {{tr("yes"), [this] { modals.pop_back(); start_wizard(true); }}, {tr("no"), [this] { modals.pop_back(); }}});
        });
        r.desc = trf("d_recomp", {{"t", mins(compile_estimate_s(g, lvl))}});
        rows.push_back(std::move(r));
      }
      {
        Row r = choice_row(g, p + "ad_opt", "ad_opt", "d_opt", "l_optlevel",
                           {{0, "-Og"}, {1, "-O1"}, {2, "-O2"}});
        r.value += " · ~" + mins(compile_estimate_s(g, lvl));
        std::string built = built_opt_flag(g);
        if (!built.empty() && built != "?" && built != opt_flag(lvl))
          r.desc = trf("d_opt_pending", {{"o", "-O" + built}});
        r.act = [this, built, lvl] {
          if (built.empty() || built == opt_flag(lvl)) return nudge(foc);
          confirm(tr("ad_recomp"), trf("q_recomp", {{"g", th[(int)game].name}}),
                  {{tr("yes"), [this] { modals.pop_back(); start_wizard(true); }}, {tr("no"), [this] { modals.pop_back(); }}});
        };
        rows.push_back(std::move(r));
      }
      {
        Row r = action_row(p + "ad_verify", "ad_verify", "d_verify", [this, g, gdir] {
          if (verify || gdir.empty()) return nudge(foc);
          verify = std::make_shared<VerifyJob>();
          verify->game = g;
          start_verify(verify, gdir);
          audio::play("ok");
        });
        if (verify && verify->game == g)
          r.value = std::to_string((int)(verify->progress.load() * 100)) + " %";
        rows.push_back(std::move(r));
      }
      rows.push_back(action_row(p + "ad_iso", "ad_iso", "d_iso", [this] { start_wizard(false); }));
      rows.push_back(action_row(p + "ad_logs", "ad_logs", "d_logs", [] { open_in_explorer(paths().logs()); }));
      rows.push_back(choice_row(g, p + "ad_loglvl", "ad_loglvl", "", "l_loglevel", {{0, tr("v_normal")}, {1, tr("v_verbose")}}));
      {
        Row r;
        r.kind = Row::Choice;
        r.id = p + "ad_dir";
        r.label = tr("ad_dir");
        int n = (int)st.variants.size();
        r.n = n;
        r.cur = std::max(0, st.active);
        r.value = v ? pathstr(u8path(v->dir).filename()) + " · " + patch_label(v->patch, false) : "—";
        r.desc = v ? v->dir : tr("s_noiso");
        if (n > 1)
          r.adjust = [g, n](int d) {
            auto& s = store().st(g);
            s.active = ((s.active + d) % n + n) % n;
            store().save_games();
            audio::play("tick");
          };
        r.act = [gdir] {
          if (!gdir.empty()) open_in_explorer(gdir);
        };
        rows.push_back(r);
      }
      if (!store().launcher.recomp_dir.empty() || !getenv_str("P2_RECOMP_DIR").empty()) {
        // a folder chosen by hand: its own version, no choice
        rows.push_back(info_row(p + "ad_ver", tr("ad_ver"),
                                recomp().ok() ? "Saumayd " + recomp().version : tr("e_norecomp_s"),
                                recomp().ok() ? pathstr(recomp().root) : tr("e_norecomp")));
      } else {
        // Recomp release, for both games (one recomp folder builds both). Switching recompiles.
        std::vector<std::string> vers = recomp_versions();
        std::string cur = wanted_recomp_version();
        auto label = [](const std::string& v) {
          return "Saumayd " + v + " · " + tr(recomp_prerelease(v) ? "v_prerelease" : "v_stable") +
                 (v == default_recomp_version() ? " · " + tr("v_default") : "");
        };
        Row r;
        r.kind = Row::Choice;
        r.id = p + "ad_recompver";
        r.label = tr("ad_ver");
        r.n = (int)vers.size();
        for (int i = 0; i < r.n; ++i)
          if (vers[i] == cur) r.cur = i;
        r.value = label(cur);
        r.desc = trf("d_recompver", {{"t", mins(compile_estimate_s(g, lvl))}}) +
                 (recomp().ok() && recomp().version == cur ? " · " + pathstr(recomp().root) : "");
        auto pick = [this, vers, cur, g, lvl, mins](int d) {
          if (vers.size() < 2) return nudge(foc);
          int i = 0;
          for (int k = 0; k < (int)vers.size(); ++k)
            if (vers[k] == cur) i = k;
          std::string next = vers[((i + d) % (int)vers.size() + (int)vers.size()) % (int)vers.size()];
          confirm(tr("ad_ver"), trf("q_recompver", {{"v", next}, {"t", mins(compile_estimate_s(g, lvl))}}),
                  {{tr("yes"), [this, next] {
                      store().launcher.recomp_version = next;
                      store().save_launcher();
                      recomp() = locate_recomp(store().launcher.recomp_dir);
                      modals.pop_back();
                      if (store().st(game).cur()) start_wizard(true);  // installs the release if needed
                      else toast(trf("t_recompver", {{"v", next}}));
                    }},
                   {tr("no"), [this] { modals.pop_back(); }}});
        };
        r.adjust = pick;
        r.act = [pick] { pick(1); };
        rows.push_back(std::move(r));
      }
      rows.push_back(toggle_row(g, p + "ad_discord", "ad_discord", "d_discord", "discord_rpc"));
      {
        Row r = action_row(p + "ad_reset", "ad_reset", "d_reset", [this, g] {
          confirm(tr("ad_reset"), trf("q_reset", {{"g", th[(int)game].name}}),
                  {{tr("yes"), [this, g] {
                      store().cfg(g) = default_game_settings(g);
                      store().save_games();
                      modals.pop_back();
                      toast(tr("t_reset"));
                    }},
                   {tr("no"), [this] { modals.pop_back(); }}});
        });
        r.danger = true;
        rows.push_back(r);
      }
      break;
    }
    default: break;
  }
  return rows;
}

void App::request_patch(GameId g, const std::string& pid) {
  GameState& st = store().st(g);
  for (size_t i = 0; i < st.variants.size(); ++i)
    if (st.variants[i].patch == pid) {
      st.active = (int)i;
      store().save_games();
      toast(tr("t_patch"));
      audio::play("ok");
      return;
    }
  const Patch* p = find_patch(pid);
  if (!p) return;
  if (paths().recomplauncher && !p->original()) {
    confirm(tr("q_rlwiz"), tr("p_rlnote"), {{tr("ok"), [this] { modals.pop_back(); }}});
    return;
  }
  if (!p->original() && !p->downloadable()) {
    confirm(expand(p->name), p->note.empty() ? tr("p_unavail") : p->note, {{tr("ok"), [this] { modals.pop_back(); }}});
    return;
  }
  if (p->original()) {
    start_wizard(false, pid);
    return;
  }
  const Patch* d = download_of(p);
  std::string src = d->source.empty() ? d->url : d->source;
  confirm(tr("q_dl"),
          trf("q_dl_t", {{"n", expand(p->name)}, {"z", human_size(d->size, decimal_comma())}, {"s", src}}) + " " +
              trf("q_dl_lic", {{"l", d->license}}),
          {{tr("yes"), [this, pid] { modals.pop_back(); start_wizard(false, pid); }},
           {tr("no"), [this] { modals.pop_back(); }}});
}

// Patch cards (hub and wizard). Returns the id of the focused card's patch (for the credits block).
std::string patch_cards(App& a, GameId g, float x, float y, Zone z, std::function<void(const std::string&)> pick,
                        const std::string& selected) {
  Gfx& gx = a.g;
  Theme& t = a.th[(int)g];
  auto list = patches_for(g);
  const GameState& st = store().st(g);
  std::string active = selected.empty() && st.cur() ? st.cur()->patch : selected;
  std::string focused_patch;
  float cw = 186, ch = 150, gap = 16;
  for (size_t i = 0; i < list.size(); ++i) {
    const Patch* p = list[i];
    std::string id = std::string("card_") + gid_str(g) + "_" + p->id + (z == Zone::Wiz ? "_w" : "");
    float cx = x + i * (cw + gap);
    float f = a.focus_t(id);
    bool on = p->id == active;
    bool installed = false;
    for (auto& v : st.variants)
      if (v.patch == p->id) installed = true;
    float lift = -6 * f;
    Col bg = on ? t.ink : Col{239, 239, 239, 255};
    Col fg = on ? Col{255, 255, 255, 255} : Col{17, 17, 17, 255};
    float c = 18;
    if (f > .01f)
      gx.fill_poly({{cx - 5, y - 5 + lift}, {cx + cw + 5, y - 5 + lift}, {cx + cw + 5, y + ch - c + 5 + lift},
                    {cx + cw - c + 5, y + ch + 5 + lift}, {cx - 5, y + ch + 5 + lift}},
                   with_a({17, 17, 17, 255}, f));
    gx.fill_poly({{cx, y + lift}, {cx + cw, y + lift}, {cx + cw, y + ch - c + lift}, {cx + cw - c, y + ch + lift}, {cx, y + ch + lift}}, bg);
    ddraw(gx, p->code, 52, cx + 14, y + 8 + lift, fg, f);
    draw(gx, BC_SB, 16, ellipsize(gx, BC_SB, 16, expand(p->name), cw - 28), cx + 14, y + 74 + lift, fg);
    draw(gx, BARLOW_M, 14, ellipsize(gx, BARLOW_M, 14, p->author, cw - 28), cx + 14, y + 94 + lift, with_a(fg, .75f));
    std::string status = installed || p->original() && installed ? tr("p_inst")
                         : p->status == "wip" ? tr("p_wip") : p->original() ? tr("p_iso") : tr("p_dl");
    if (on && z != Zone::Wiz) status = tr("p_active");
    Col sc = on ? Col{255, 255, 255, 255} : t.ink;
    gx.star(cx + 20, y + ch - 22 + lift, 12, 0, sc);
    draw(gx, BC_B, 14, status, cx + 32, y + ch - 31 + lift, sc);
    std::string pid = p->id;
    a.reg(id, {cx, y, cw, ch}, z, [pick, pid] { pick(pid); });
    if (a.focused(id)) focused_patch = pid;
  }
  return focused_patch.empty() ? active : focused_patch;
}

void patch_credits(App& a, GameId g, const std::string& pid, float x, float y, float w) {
  const Patch* p = find_patch(pid);
  if (!p) return;
  Gfx& gx = a.g;
  Col k{154, 154, 154, 255}, v{17, 17, 17, 255};
  std::vector<std::pair<std::string, std::string>> rows = {
      {tr("p_auth"), p->author},
      {tr("p_lic"), p->license.empty() ? "—" : p->license},
      {tr("p_req"), [&] {
         std::string s;
         for (auto& r : p->editions) s += (s.empty() ? "" : ", ") + r;
         return s.empty() ? std::string("—") : s;
       }()},
      {tr("p_src"), p->source.empty() ? (p->original() ? tr("p_yourdisc") : tr("p_tbd")) : p->source}};
  for (auto& [kk, vv] : rows) {
    draw(gx, BC_SB, 17, kk, x, y, k);
    draw(gx, BARLOW_SB, 16, ellipsize(gx, BARLOW_SB, 16, vv, w - 150), x + 150, y, v);
    y += 26;
  }
  if (!p->original()) draw_wrapped(gx, BARLOW_M, 14, tr("p_note"), x, y + 6, w, k, 18, 2);
}

void App::draw_hub() {
  Theme& t = T();
  g.fill_poly_tex({{0, 0}, {W, 0}, {W, H}, {0, H}}, t.bg);
  stars_decor(3 + (int)game, {700, 20, 560, 90}, t.c2);
  logo(40, 30, 300, game, enter_t0, false);
  // section title
  {
    double p = prog(cat_t0, 450);
    float e = (float)eo(p);
    std::string title = tr(kCats[cat]);
    for (auto& ch : title)
      if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    g.alpha = e;
    Col sh = t.fgi;
    ddraw(g, title, 66, 390 + 40 * (1 - e), 36, t.fg, 0, 0, &sh, {5, 5});
    g.alpha = 1;
  }
  // categories
  for (int i = 0; i < 7; ++i) {
    std::string id = "cat_" + std::to_string(i);
    float y = 146 + i * 59, x = 40;
    float f = focus_t(id);
    bool sel = i == cat;
    double pe = prog(enter_t0, 500, 200 + 45 * i);
    g.offset = {-50 * (1 - (float)eo(pe)), 0};
    Outline o = make_outline(id + tr(kCats[i]), false);
    auto P = [&](V2 fr) {
      V2 p{x - 6 + fr.x * 312, y - 3 + fr.y * 58};
      p.x -= (p.y - (y + 26)) * kSkew;
      return p;
    };
    Col bg = sel ? (f > .5f ? Col{255, 255, 255, 255} : t.c2) : Col{10, 10, 10, 209};
    g.fill_poly({P(o.c[0]), P(o.c[1]), P(o.c[2]), P(o.c[3])}, bg);
    if (!sel && f > .01f) {
      float gw = f;
      g.fill_poly({P(o.c[0]), P({o.c[0].x + (o.c[1].x - o.c[0].x) * gw, o.c[1].y}),
                   P({o.c[3].x + (o.c[2].x - o.c[3].x) * gw, o.c[2].y}), P(o.c[3])},
                  {255, 255, 255, 255});
    }
    Col tc = sel || f > .5f ? Col{11, 11, 12, 255} : Col{255, 255, 255, 255};
    std::string label = tr(kCats[i]);
    for (auto& ch : label)
      if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    ddraw(g, label, 28, x + 22 + o.tx * f, y + 9, tc, f);
    if (f > .01f) g.star(x + 300, y + 2, 28 * f, -90 * (1 - f), t.c2);
    g.offset = {};
    int ci = i;
    Widget w;
    w.id = id;
    w.r = {x, y, 300, 52};
    w.zone = Zone::Cats;
    w.act = [this, ci] {
      cat = ci;
      focus_first(Zone::Pan);
    };
    reg(w);
    if (focused(id) && cat != i) {  // focusing a category shows it right away
      cat = i;
      cat_t0 = now();
      audio::play("tab");
    }
  }
  draw_wrapped(g, BARLOW_SB, 15, trf("indep", {{"g", t.name}}), 40, 578, 300, t.fg, 19, 3);

  // white panel
  float px = 378, py = 124, pw = 860, ph = 520, c = 28;
  double pp = prog(cat_t0, 380);
  g.fill_poly({{px + c, py}, {px + pw, py}, {px + pw, py + ph - c}, {px + pw - c, py + ph}, {px, py + ph}, {px, py + c}},
              {255, 255, 255, 255});
  float dsy = py + ph - 66;
  std::string desc = tr(kCatDesc[cat]);
  Rect area{px + 20, py + 24, pw - 40, dsy - 24 - (py + 24)};
  if (cat == 0) {
    // play: big button + sheet
    GameId gid = game;
    bool ready = game_status(game) == GameStatus::Ready;
    button(std::string("hub_play_") + gid_str(game), ready ? tr("play") : tr("prep"), ready ? tr("play_s") : tr("prep_s"),
           px + 56, py + 60, 4, Zone::Pan, [this, gid, ready] {
             if (ready) launch_game(gid);
             else start_wizard(false);
           });
    const GameState& st = store().st(game);
    const GameSettings& gs = store().cfg(game);
    std::vector<std::pair<std::string, std::string>> sheet = {
        {tr("s_lang"), st.cur() ? patch_label(st.cur()->patch) : "—"},
        {"ISO", st.disc_id.empty() ? tr("s_noiso") : st.disc_id + " · " + region_name(st.disc_id)},
        {tr("g_res"), res_label(gs.get("internal_scale"))},
        {tr("g_fps"), hz_label(gs.get("framerate_mode"))},
        {tr("g_backend"), backend_label(gs.get("gpu_backend"))},
        {tr("s_exe"), std::string(gid_profile(game)) + ".exe" + (recomp().built(game) ? "" : " · " + tr("p_missing"))},
        {tr("s_time"), human_duration(st.playtime)}};
    float yy = py + 210;
    for (auto& [k, v] : sheet) {
      draw(g, BC_SB, 18, k, px + 60, yy, {154, 154, 154, 255});
      draw(g, BARLOW_SB, 18, ellipsize(g, BARLOW_SB, 18, v, 520), px + 260, yy, {17, 17, 17, 255});
      yy += 30;
    }
    help = {{Act::A, tr("select")}, {Act::LB, tr("tabs"), Act::RB}, {Act::B, tr("back")}};
  } else if (cat == 1) {
    GameId gid = game;
    std::string fp = [&] {
      g.alpha = (float)std::min(1.0, pp * 2);
      std::string r = patch_cards(*this, game, px + 40, py + 46, Zone::Pan, [this, gid](const std::string& pid) {
        request_patch(gid, pid);
      }, "");
      g.alpha = 1;
      return r;
    }();
    if (paths().recomplauncher) {
      g.rect(px + 40, py + 214, pw - 80, 40, {17, 17, 17, 255});
      draw_wrapped(g, BARLOW_SB, 15, tr("p_rlnote"), px + 54, py + 220, pw - 110, {255, 255, 255, 255}, 18, 2);
    }
    patch_credits(*this, game, fp, px + 44, py + 270, pw - 88);
    desc = tr("d_patch");
    help = {{Act::Left, tr("move")}, {Act::A, tr("select")}, {Act::LB, tr("tabs"), Act::RB}, {Act::B, tr("back")}};
  } else {
    std::vector<Row> rows = hub_rows(cat);
    draw_rows("hub" + std::to_string(cat), rows, area, Zone::Pan, t.ink, false);
    bool adj = false, bind = false;
    for (auto& r : rows)
      if (r.id == foc) {
        if (!r.desc.empty()) desc = r.desc;
        adj = r.kind == Row::Choice || r.kind == Row::Toggle || r.kind == Row::Slider;
        bind = r.kind == Row::Bind;
      }
    if (listen_bind >= 0) help = {{Act::B, tr("r_cancel")}};
    else if (foc_zone == Zone::Pan && bind)
      help = {{Act::A, tr("remap")}, {Act::X, tr("reset")}, {Act::Up, tr("move")}, {Act::B, tr("back")}};
    else if (foc_zone == Zone::Pan && adj)
      help = {{Act::Left, tr("change")}, {Act::Up, tr("move")}, {Act::X, tr("reset")}, {Act::LB, tr("tabs"), Act::RB}, {Act::B, tr("back")}};
    else
      help = {{Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::LB, tr("tabs"), Act::RB}, {Act::B, tr("back")}};
  }
  if (foc_zone == Zone::Cats)
    help = {{Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::LB, tr("tabs"), Act::RB}, {Act::B, tr("back")}};
  // description bar
  g.fill_poly({{px, dsy}, {px + pw, dsy}, {px + pw, py + ph - c}, {px + pw - c, py + ph}, {px, py + ph}}, {11, 11, 12, 255});
  g.star(px + 30, dsy + 33, 18, 0, t.c2);
  draw_wrapped(g, BARLOW_M, 18, desc, px + 52, dsy + 10, pw - 90, {255, 255, 255, 255}, 23, 2);
  top_bar(false);
}

}  // namespace p2::ui
