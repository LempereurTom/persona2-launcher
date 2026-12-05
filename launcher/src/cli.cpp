#include "cli.h"

#include <windows.h>

#include <ctime>

#include "catalogue.h"
#include "i18n.h"
#include "paths.h"
#include "prepare.h"
#include "updates.h"
#include "verify.h"
#include "recomp.h"

namespace p2 {

Args parse_args(int argc, wchar_t** argv) {
  Args a;
  for (int i = 1; i < argc; ++i) {
    std::string s = narrow(argv[i]);
    if (s.rfind("--", 0) != 0) {
      a.kv["_pos"] = s;
      continue;
    }
    s = s.substr(2);
    size_t eq = s.find('=');
    if (eq != std::string::npos) {
      std::string k = s.substr(0, eq), v = s.substr(eq + 1);
      // two translations ticked for one game on RecompLauncher's setup screen
      if (k.rfind("patch-", 0) == 0 && a.has(k) && a.get(k) != v) a.kv["_conflict"] = k.substr(6);
      a.kv[k] = v;
    } else if ((s == "play" || s == "data" || s == "game" || s == "is" || s == "ep") && i + 1 < argc &&
               std::wstring(argv[i + 1]).rfind(L"--", 0) != 0) {
      a.kv[s] = narrow(argv[++i]);
    } else {
      a.kv[s] = "1";
    }
  }
  return a;
}

void cli_out(const std::string& line) {
  static HANDLE h = nullptr;
  if (!h) {
    h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE || GetFileType(h) == FILE_TYPE_UNKNOWN) {
      if (AttachConsole(ATTACH_PARENT_PROCESS))
        h = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
  }
  if (!h || h == INVALID_HANDLE_VALUE) return;
  std::string s = line + "\n";
  DWORD w;
  WriteFile(h, s.data(), (DWORD)s.size(), &w, nullptr);
}

static const char* kStepNames[6] = {"Checking the disc image", "Applying the translation patch",
                                    "Extracting EBOOT", "Recompiling the game code", "Compiling",
                                    "Linking and testing"};

int cli_prepare(const Args& a) {
  struct Want {
    GameId g;
    std::string image, patch;
  };
  if (a.has("_conflict")) {
    cli_out("wrong-input " + a.get("_conflict") + " Pick only one translation for this game.");
    return 2;
  }
  std::vector<Want> wants;
  for (GameId g : {GameId::IS, GameId::EP}) {
    std::string img = a.get(gid_str(g));
    if (img.empty() && a.get("game").size() && a.get("play") == gid_str(g)) img = a.get("game");
    if (img.empty()) continue;
    std::string code = a.get(std::string("patch-") + gid_str(g));
    std::string pid = std::string(gid_str(g)) + "-" + (code.empty() ? "vo" : lower(code));
    if (!find_patch(pid)) {
      cli_out("wrong-input " + std::string(gid_str(g)) + " Unknown patch " + code);
      return 2;
    }
    wants.push_back({g, img, pid});
  }
  if (wants.empty()) {
    cli_out("progress 1 Nothing to prepare");
    return 0;
  }
  // Already done? (same image, same patch, exe present)
  bool all_done = true;
  for (auto& w : wants) {
    adopt_existing_variants(w.g);
    const GameState& s = store().st(w.g);
    std::error_code ec;
    bool done = recomp().built(w.g) && s.cur() && s.cur()->patch == w.patch && s.iso == w.image &&
                fs::exists(u8path(s.cur()->dir) / "EBOOT.ELF", ec);
    all_done = all_done && done && !a.has("force") && !a.has("stage-only");
  }
  if (all_done) {
    cli_out("progress 1 Already built");
    return 0;
  }
  int n = (int)wants.size();
  for (int i = 0; i < n; ++i) {
    PrepareJob job;
    PrepareRequest req;
    req.game = wants[i].g;
    req.image = u8path(wants[i].image);
    req.patch_id = wants[i].patch;
    req.allow_download = true;  // ticking the patch on RecompLauncher's setup screen is the player's consent
    req.force_rebuild = a.has("force");
    req.stage_only = a.has("stage-only");  // dev/CI: build the game folder only
    std::thread t([&] { run_prepare(job, req); });
    int last_step = -1, last_setup = 0;
    double last_p = -1;
    while (!job.done) {
      Sleep(250);
      double p = (i + job.progress()) / n;
      int st = job.step;
      if (st != last_step || p - last_p >= 0.01 || job.setup != last_setup) {
        last_setup = job.setup;
        char buf[32];
        snprintf(buf, sizeof buf, "%.3f", std::min(p, 0.999));
        int su = job.setup;
        std::string what = su == 1   ? "First setup: downloading the recompilation"
                           : su == 2 ? "First setup: installing the build tools (MSYS2, about 3 GB, a few minutes)"
                           : st < 6  ? kStepNames[st]
                                     : "Finishing";
        cli_out(std::string("progress ") + buf + " " + (n > 1 ? std::string(gid_str(req.game)) + ": " : "") + what);
        last_step = st;
        last_p = p;
      }
    }
    t.join();
    if (!job.ok) {
      std::string e = job.error;
      std::string human = tr(e);
      if (job.exit_code == 10 || job.exit_code == 11) {
        cli_out("wrong-input " + std::string(gid_str(req.game)) + " " + human);
        return job.exit_code;
      }
      cli_out("error " + human);
      for (auto& l : split(job.last_log(12), '\n'))
        if (!l.empty()) cli_out("log " + l);
      return job.exit_code == 14 ? 14 : 1;
    }
  }
  cli_out("progress 1 Done");
  return 0;
}

int cli_play(const Args& a) {
  std::string which = a.get("play");
  GameId g = which == "ep" ? GameId::EP : GameId::IS;
  if (which != "is" && which != "ep") {
    cli_out("error --play must be is or ep");
    return 2;
  }
  adopt_existing_variants(g);
  GameState& s = store().st(g);
  if (game_status(g) != GameStatus::Ready) {
    cli_out("error " + std::string(gid_str(g)) + " is not prepared");
    return 12;
  }
  if (exe_running(recomp().exe(g))) {
    cli_out("error " + std::string(gid_str(g)) + " is already running");
    return 13;
  }
  apply_recomp_config(g);
  std::time_t t = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
  fs::path log = paths().logs() / (std::string(gid_str(g)) + "-" + stamp + ".log");
  int64_t t0 = now_unix();
  Spawned sp = spawn_logged(game_command(g, u8path(s.cur()->dir)), game_env(g), log);
  if (!sp.handle) {
    cli_out("error cannot start " + pathstr(recomp().exe(g)));
    return 13;
  }
  WaitForSingleObject((HANDLE)sp.handle, INFINITE);
  int code = 0;
  process_running(sp, &code);
  close_spawned(sp);
  s.last_session = now_unix();
  s.playtime += s.last_session - t0;
  read_back_recomp_config(g);
  store().save_games();
  return code;
}

int cli_check(const Args& a) {
  const Paths& P = paths();
  cli_out("P2Launcher " P2L_VERSION);
  cli_out("data=" + pathstr(P.data) + (P.portable ? " (portable)" : "") + (P.recomplauncher ? " (RecompLauncher)" : ""));
  const RecompInfo& r = recomp();
  cli_out("recomp=" + (r.ok() ? pathstr(r.root) + " " + r.version : std::string("not found")));
  cli_out("msys2=" + (r.msys.empty() ? std::string("not found") : pathstr(r.msys)));
  for (GameId g : {GameId::IS, GameId::EP}) {
    adopt_existing_variants(g);
    const GameState& s = store().st(g);
    std::string opt = built_opt_flag(g);
    cli_out(std::string(gid_str(g)) + ": exe=" + (r.built(g) ? "yes" : "no") + (opt.empty() ? "" : " opt=O" + opt) +
            " status=" + (game_status(g) == GameStatus::Ready ? "ready" : "setup"));
    for (size_t i = 0; i < s.variants.size(); ++i)
      cli_out(std::string("  ") + ((int)i == s.active ? "*" : " ") + " " + s.variants[i].patch + " " + s.variants[i].dir +
              ((int)i == s.active && variant_outdated(g) ? "  (outdated patch: prepare again)" : ""));
  }
  store().save_games();
  if (a.has("updates"))  // network: only when asked
    for (auto& u : check_updates(true)) cli_out("update " + u.what + " " + u.current + " -> " + u.latest + " " + u.url);
  return 0;
}

int cli_verify(const Args& a) {
  std::string which = a.get("verify");
  if (which != "is" && which != "ep") {
    cli_out("error --verify must be is or ep");
    return 2;
  }
  GameId g = which == "is" ? GameId::IS : GameId::EP;
  adopt_existing_variants(g);
  const GameState& s = store().st(g);
  if (!s.cur()) {
    cli_out("error " + which + " is not prepared");
    return 1;
  }
  double last = -1;
  VerifyResult r = verify_variant(g, u8path(s.cur()->dir), [&](double p) {
    if (p - last >= .05) {
      char buf[32];
      snprintf(buf, sizeof buf, "%.3f", p);
      cli_out(std::string("progress ") + buf + " Verifying");
      last = p;
    }
    return true;
  });
  for (auto& [k, d] : r.problems) cli_out("problem " + k + (d.empty() ? "" : " " + d) + " · " + trf(k, {{"f", d}}));
  cli_out((r.problems.empty() ? "ok " : "failed ") + std::to_string(r.files) + " files" + (r.adopted ? " (manifest written)" : ""));
  return r.problems.empty() ? 0 : 1;
}

}  // namespace p2
