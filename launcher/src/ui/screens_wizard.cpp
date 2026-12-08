// First-launch wizard: image -> detection -> patch -> preparation (UI-SPEC §4).
#include <mutex>
#include <thread>

#include "catalogue.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "sha.h"
#include "ui/app.h"
#include "ui/audio.h"
#include "ui/text.h"

namespace p2::ui {

using namespace text;

std::string patch_cards(App& a, GameId g, float x, float y, Zone z, std::function<void(const std::string&)> pick,
                        const std::string& selected);
void patch_credits(App& a, GameId g, const std::string& pid, float x, float y, float w);
void pick_file(int kind);

struct DetectJob {
  std::atomic<bool> done{false};
  std::atomic<double> hash{0};
  std::atomic<bool> hashing{false};
  bool cancel = false;
  DiscInfo info;
  std::string sha1;
};

void App::start_wizard(bool rebuild, const std::string& patch) {
  wiz = Wizard{};
  wiz.rebuild = rebuild;
  wiz.t0 = now();
  const GameState& st = store().st(game);
  std::error_code ec;
  if (rebuild) {
    const Variant* v = st.cur();
    if (!v) {
      toast(tr("s_noiso"));
      return;
    }
    wiz.patch_id = v->patch;
    wiz.step = 3;
    wiz.job = std::make_shared<PrepareJob>();
    PrepareRequest req;
    req.game = game;
    req.patch_id = v->patch;
    req.existing_dir = u8path(v->dir);
    req.force_rebuild = true;
    req.allow_download = true;  // after a recomp version switch: installs the chosen release
    start_prepare(wiz.job, req);
  } else {
    wiz.patch_id = patch;
    if (!patch.empty() && !st.iso.empty() && fs::exists(u8path(st.iso), ec)) {
      wiz.image = st.iso;  // known image: go straight to detection
      wiz.step = 1;
    }
  }
  go(Screen::Wizard, true);
  foc.clear();
  foc_zone = Zone::Wiz;
}

static const char* kStepKeys[4] = {"w_s1", "w_s2", "w_s3", "w_s4"};
static const char* kPrepSteps[6] = {"ps1", "ps2", "ps3", "ps4", "ps5", "ps6"};

void App::draw_wizard() {
  Theme& t = T();
  g.fill_poly_tex({{0, 0}, {W, 0}, {W, H}, {0, H}}, t.bg);
  stars_decor(9, {900, 20, 360, 120}, t.c2);
  logo(40, 30, 300, game, enter_t0, false);
  // title and steps
  {
    Col sh = t.fgi;
    std::string title = wiz.rebuild ? tr("ad_recomp") : tr("w_title");
    for (auto& ch : title)
      if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    ddraw(g, title, 50, 390, 40, t.fg, 0, 0, &sh, {4, 4});
    float x = 392;
    int cur = std::min(wiz.step, 3);
    for (int i = 0; i < 4; ++i) {
      std::string s = std::to_string(i + 1) + ". " + tr(kStepKeys[i]);
      float tw = width(g, BC_B, 17, s) + 24;
      bool on = i == cur, past = i < cur;
      if (on) g.stripes(x, 108, tw, 30, t.c, t.c2, 28, (float)(reduced() ? 0 : now() / 40));
      else g.skew_rect(x, 108, tw, 30, past ? Col{255, 255, 255, 255} : Col{11, 11, 12, 200});
      if (on) clock().busy = clock().busy || !reduced();
      draw(g, BC_B, 17, s, x + 12, 113, on ? Col{255, 255, 255, 255} : past ? Col{11, 11, 12, 255} : Col{200, 200, 200, 255});
      x += tw + 10;
    }
  }
  float px = 40, py = 176, pw = 1176, ph = 456, c = 28;
  double pin = prog(wiz.t0, 380);
  g.offset = {36 * (1 - (float)eo(pin)), 0};
  g.fill_poly({{px + c, py}, {px + pw, py}, {px + pw, py + ph - c}, {px + pw - c, py + ph}, {px, py + ph}, {px, py + c}},
              {255, 255, 255, 255});
  Col dark{17, 17, 17, 255}, grey{154, 154, 154, 255};
  GameId gid = game;
  auto next_step = [this](int s) {
    wiz.step = s;
    wiz.t0 = now();
    foc.clear();
    audio::play("go");
    dirty = true;
  };
  switch (wiz.step) {
    case 0: {  // choose the image
      float dx = px + 40, dy = py + 40, dw = 700, dh = 300;
      for (int i = 0; i < 44; ++i) {  // dashed drop zone
        float s = i / 44.f;
        g.rect(dx + s * dw, dy, dw / 88, 3, t.ink);
        g.rect(dx + s * dw, dy + dh - 3, dw / 88, 3, t.ink);
      }
      for (int i = 0; i < 20; ++i) {
        float s = i / 20.f;
        g.rect(dx, dy + s * dh, 3, dh / 40, t.ink);
        g.rect(dx + dw - 3, dy + s * dh, 3, dh / 40, t.ink);
      }
      g.flame(dx + dw / 2, dy + 90, 34, t.c2, t.f1, t.f2);
      draw(g, ANTON, 34, tr("w_drop"), dx + dw / 2, dy + 150, dark, 1);
      draw_wrapped(g, BARLOW_M, 17, tr("w_drop_s"), dx + 60, dy + 200, dw - 120, grey, 22, 3);
      button("wiz_browse", tr("w_browse"), "", px + 790, py + 60, 2, Zone::Wiz, [] { pick_file(1); });
      const GameState& st = store().st(game);
      std::error_code ec;
      if (!st.iso.empty() && fs::exists(u8path(st.iso), ec)) {
        button("wiz_last", tr("w_last"), ellipsize(g, BC_SB, 15, pathstr(u8path(st.iso).filename()), 300), px + 790, py + 130, 2,
               Zone::Wiz, [this] {
                 wiz.image = store().st(game).iso;
                 wiz.step = 1;
                 wiz.t0 = now();
                 foc.clear();
               });
      }
      draw_wrapped(g, BARLOW_M, 15, game == GameId::IS ? tr("w_need_is") : tr("w_need_ep"), px + 790, py + 250, 340, grey, 20, 5);
      help = {{Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::B, tr("back")}};
      break;
    }
    case 1: {  // detection
      if (!wiz.detect) {
        auto d = std::make_shared<DetectJob>();
        wiz.detect = d;
        std::string img = wiz.image;
        std::thread([d, img] {
          d->info = inspect_disc(u8path(img));
          if (d->info.ok && d->info.format == "ISO") {
            d->hashing = true;
            hash_file(u8path(img), &d->sha1, nullptr, [d](double p) {
              d->hash = p;
              return !d->cancel;
            });
          }
          d->done = true;
        }).detach();
      }
      auto& d = *wiz.detect;
      clock().busy = clock().busy || !d.done;
      float x = px + 50, y = py + 40;
      draw(g, BC_SB, 18, tr("w_file"), x, y, grey);
      draw(g, BARLOW_SB, 18, ellipsize(g, BARLOW_SB, 18, pathstr(u8path(wiz.image).filename()), 900), x + 200, y, dark);
      y += 34;
      if (d.done || d.hashing) {
        const DiscInfo& i = d.info;
        std::vector<std::pair<std::string, std::string>> lines = {
            {tr("w_game"), i.game == 0 ? "Persona 2: Innocent Sin" : i.game == 1 ? "Persona 2: Eternal Punishment" : "—"},
            {tr("w_code"), i.disc_id.empty() ? "—" : i.disc_id + " · " + i.format},
            {tr("w_region"), region_name(i.disc_id)},
            {tr("w_size"), human_size(i.size, decimal_comma())}};
        for (size_t k = 0; k < lines.size(); ++k) {
          double p = prog(wiz.t0, 300, 100 + 120 * k);
          g.alpha = (float)p;
          draw(g, BC_SB, 18, lines[k].first, x, y, grey);
          draw(g, BARLOW_SB, 18, lines[k].second, x + 200, y, dark);
          y += 34;
        }
        g.alpha = 1;
        if (d.hashing) {
          draw(g, BC_SB, 18, tr("w_hash") + " SHA-1", x, y, grey);
          float bw = 600;
          g.skew_rect(x + 200, y + 4, bw, 16, {226, 226, 226, 255});
          float hp = d.done ? 1.f : (float)d.hash.load();
          g.clip({x + 190, y, 10 + bw * hp, 24});
          g.stripes(x + 190, y + 4, bw + 20, 16, t.c, t.c2, 28, (float)(reduced() ? 0 : now() / 30));
          g.unclip();
          if (d.done) draw(g, BARLOW_SB, 15, d.sha1, x + 200, y + 26, grey);
          y += 60;
        }
      }
      if (d.done) {
        const DiscInfo& i = d.info;
        bool right_game = i.ok && i.game == (int)game;
        std::string msg = !i.ok ? tr(i.error.empty() ? "w_unknown" : i.error)
                          : !right_game ? tr("e_wronggame") : i.eboot_encrypted ? tr("w_encrypted") : tr("w_ok");
        bool ok = right_game;
        g.star(x + 10, y + 16, 22, 0, ok ? t.ink : Col{17, 17, 17, 255});
        draw_wrapped(g, BARLOW_SB, 18, msg, x + 32, y + 4, 760, ok ? t.ink : dark, 22, 3);
        if (!ok && right_game == false && i.ok && i.game >= 0) {
          GameId og = (GameId)i.game;
          button("wiz_switch", tr("w_switchgame"), "", px + 880, py + 300, 2, Zone::Wiz, [this, og] {
            std::string img = wiz.image;
            switch_game(og);
            wiz.step = 1;
            wiz.image = img;
            wiz.detect.reset();
            wiz.t0 = now();
          });
        }
        if (ok) {
          // default patch for this edition: the one asked for, else the first translation that fits
          if (wiz.patch_id.empty() || !find_patch(wiz.patch_id)) {
            wiz.patch_id = std::string(gid_str(game)) + "-vo";
            for (auto* p : patches_for(game))
              if (!p->original() && p->downloadable() &&
                  std::find(p->editions.begin(), p->editions.end(), i.disc_id) != p->editions.end())
                wiz.patch_id = p->id;
          }
          Widget w;
          button("wiz_next", tr("next"), "", px + 880, py + 370, 4, Zone::Wiz, [next_step] { next_step(2); });
          for (auto& wd : widgets)
            if (wd.id == "wiz_next") wd.prio = true;
          if (foc.empty() || foc == "wiz_other") foc = "wiz_next";
        }
        button("wiz_other", tr("w_other"), "", px + 880, py + (ok ? 300 : 370), 2, Zone::Wiz, [this] {
          wiz.step = 0;
          wiz.detect.reset();
          wiz.t0 = now();
          foc.clear();
        });
        if (ok && wiz.t0 > 0 && prog(wiz.t0, 2600) >= 1 && !wiz.detect->cancel) {
        }
      }
      help = {{Act::Up, tr("move")}, {Act::A, tr("select")}, {Act::B, tr("back")}};
      break;
    }
    case 2: {  // patch
      std::string fp = patch_cards(*this, game, px + 40, py + 40, Zone::Wiz, [this](const std::string& pid) {
        const Patch* p = find_patch(pid);
        if (p && !p->original() && !p->downloadable()) {
          confirm(expand(p->name), p->note.empty() ? tr("p_unavail") : p->note, {{tr("ok"), [this] { modals.pop_back(); }}});
          return;
        }
        if (p && !p->editions.empty() && wiz.detect &&
            std::find(p->editions.begin(), p->editions.end(), wiz.detect->info.disc_id) == p->editions.end()) {
          confirm(expand(p->name), trf("e_needed", {{"r", p->editions[0]}}), {{tr("ok"), [this] { modals.pop_back(); }}});
          return;
        }
        wiz.patch_id = pid;
        audio::play("tick");
      }, wiz.patch_id);
      patch_credits(*this, game, fp, px + 44, py + 220, 700);
      auto start = [this, gid] {
        const Patch* p = find_patch(wiz.patch_id);
        auto go_prep = [this, gid] {
          wiz.job = std::make_shared<PrepareJob>();
          PrepareRequest req;
          req.game = gid;
          req.image = u8path(wiz.image);
          req.patch_id = wiz.patch_id;
          req.allow_download = true;  // asked just before
          if (wiz.detect) req.known_sha1 = wiz.detect->sha1;  // hashed on the detection step: checked, not recomputed
          start_prepare(wiz.job, req);
          wiz.step = 3;
          wiz.t0 = now();
          foc.clear();
          audio::play("go");
        };
        if (p && p->downloadable()) {
          std::string have;
          std::error_code ec;
          const Patch* d = download_of(p);
          fs::path pf = paths().cache() / "patches" / d->file;
          bool cached = fs::exists(pf, ec) && fs::file_size(pf, ec) == d->size;
          if (!cached) {
            confirm(tr("q_dl"),
                    trf("q_dl_t", {{"n", expand(p->name)}, {"z", human_size(d->size, decimal_comma())}, {"s", d->source}}) +
                        " " + trf("q_dl_lic", {{"l", d->license}}),
                    {{tr("yes"), [this, go_prep] { modals.pop_back(); go_prep(); }}, {tr("no"), [this] { modals.pop_back(); }}});
            return;
          }
        }
        go_prep();
      };
      button("wiz_start", tr("w_start"), "", px + 820, py + 360, 4, Zone::Wiz, start);
      for (auto& wd : widgets)
        if (wd.id == "wiz_start") wd.prio = true;
      help = {{Act::Left, tr("move")}, {Act::A, tr("select")}, {Act::B, tr("back")}};
      break;
    }
    case 3:
    case 4: {  // preparation
      auto job = wiz.job;
      if (!job) break;
      clock().busy = clock().busy || !job->done;
      if (job->done && wiz.step == 3) {
        if (job->ok) {
          wiz.step = 4;
          audio::play("done");
          adopt_existing_variants(game);
          store().save_games();
          refresh_art(game);
          foc = "wiz_play";
        } else if (job->error == "w_cancelled") {
          wiz.step = 2;
          wiz.t0 = now();
          toast(tr("w_cancelled"));
          break;
        }
      }
      double p = job->progress();
      int pct = (int)std::floor(p * 100);
      Col big = wiz.step == 4 ? t.ink : dark;
      draw(g, ANTON, 160, std::to_string(pct) + "%", px + 50, py + 10, big);
      float x = px + 50, y = py + 210;
      // ETA from elapsed time and progress
      long long el = std::max(0LL, now_ms() - job->started_ms.load());
      if (!job->done && p > .03) {
        long long rem = (long long)(el / p * (1 - p) / 1000);
        draw(g, BC_SB, 18, tr("w_eta") + " · " + std::to_string(rem / 60) + " min " + std::to_string(rem % 60) + " s", x, y, grey);
      }
      if (job->funcs_total > 0)
        draw(g, BC_SB, 18, fmt_int(job->funcs_done) + " / " + fmt_int(job->funcs_total) + " " + tr("func"), x + 330, y, grey);
      // striped bar
      float bw = 640;
      g.skew_rect(x, y + 34, bw, 18, {226, 226, 226, 255});
      g.clip({x - 10, y + 30, 10 + bw * (float)p, 26});
      g.stripes(x - 10, y + 34, bw + 20, 18, t.c, t.c2, 28, (float)(reduced() ? 0 : now() / 30));
      g.unclip();
      // log (4 lines)
      std::string log = job->last_log(4);
      float ly = y + 74;
      for (auto& l : split(log, '\n')) {
        if (l.empty()) continue;
        draw(g, BARLOW_M, 14, ellipsize(g, BARLOW_M, 14, l, bw), x, ly, grey);
        ly += 19;
      }
      // steps list
      float sx = px + 760, sy = py + 40;
      int cur = job->step;
      for (int i = 0; i < 6; ++i) {
        bool done = i < cur || (job->done && job->ok);
        bool on = i == cur && !job->done;
        if (on) g.stripes(sx, sy - 4, 370, 34, t.c, t.c2, 28, (float)(reduced() ? 0 : now() / 40));
        if (done) g.star(sx + 14, sy + 13, 18, 0, t.ink);
        else g.circle(sx + 14, sy + 13, 4, on ? Col{255, 255, 255, 255} : grey);
        int su = job->setup;
        std::string label = i == 0 && su ? tr(su == 1 ? "pst_recomp" : "pst_msys") : tr(kPrepSteps[i]);
        draw(g, BC_SB, 19, label, sx + 34, sy, on ? Col{255, 255, 255, 255} : done ? dark : grey);
        sy += 44;
      }
      if (job->done && !job->ok) {
        std::string err = tr(job->error);
        g.rect(px + 50, py + ph - 96, 680, 64, {17, 17, 17, 255});
        draw_wrapped(g, BARLOW_SB, 16, err, px + 66, py + ph - 88, 650, {255, 255, 255, 255}, 20, 2);
        button("wiz_logs", tr("ad_logs"), "", px + 760, py + ph - 100, 2, Zone::Wiz, [] { open_in_explorer(paths().logs()); });
        button("wiz_back", tr("home"), "", px + 960, py + ph - 100, 2, Zone::Wiz, [this] { go(Screen::Home, false); });
        // keep the full log next to the others
        std::string full = job->last_log(200);
        static std::string written;
        if (written != full) {
          write_file_atomic(paths().logs() / (std::string("prepare-") + gid_str(game) + ".log"), full);
          written = full;
        }
      } else if (wiz.step == 4) {
        std::string done_t = trf("w_done", {{"g", t.name}});
        for (auto& ch : done_t)
          if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
        draw(g, ANTON, 30, done_t, px + 760, py + ph - 150, t.ink);
        GameId gg = game;
        button("wiz_play", tr("play"), "", px + 760, py + ph - 100, 4, Zone::Wiz, [this, gg] {
          go(Screen::Home, false);
          launch_game(gg);
        });
        button("wiz_home", tr("home"), "", px + 990, py + ph - 84, 2, Zone::Wiz, [this] { go(Screen::Home, false); });
        if (!reduced()) {
          clock().busy = true;
          g.star(px + pw - 70, py + 60, 60, (float)std::fmod(now() / 14000 * 360, 360), t.c2);
        }
      }
      help = job->done ? std::vector<HelpItem>{{Act::Left, tr("move")}, {Act::A, tr("select")}}
                       : std::vector<HelpItem>{{Act::B, tr("w_cancel")}};
      break;
    }
  }
  g.offset = {};
  top_bar(false);
}

// --- native file dialogs (SDL3, async callback from any thread) -----------------------------

static std::mutex g_pick_mu;
static std::vector<std::pair<int, std::string>> g_picks;

static void SDLCALL on_pick(void* user, const char* const* files, int) {
  int kind = (int)(intptr_t)user;
  if (!files || !files[0]) return;
  std::lock_guard lk(g_pick_mu);
  g_picks.push_back({kind, files[0]});
  SDL_Event e{};
  e.type = SDL_EVENT_USER;
  SDL_PushEvent(&e);
}

void pick_file(int kind) {
  static const SDL_DialogFileFilter filters[] = {{"PSP (ISO, CSO, CHD)", "iso;cso;chd"}, {"*", "*"}};
  SDL_ShowOpenFileDialog(on_pick, (void*)(intptr_t)kind, app().win, filters, 2, nullptr, false);
}

void pick_folder(int kind) { SDL_ShowOpenFolderDialog(on_pick, (void*)(intptr_t)kind, app().win, nullptr, false); }

bool take_pick(int& kind, std::string& path) {
  std::lock_guard lk(g_pick_mu);
  if (g_picks.empty()) return false;
  kind = g_picks.front().first;
  path = g_picks.front().second;
  g_picks.erase(g_picks.begin());
  return true;
}

}  // namespace p2::ui
