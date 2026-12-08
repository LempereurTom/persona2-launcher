#include "prepare.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <regex>

#include "bootstrap.h"
#include "epfr.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "sha.h"
#include "verify.h"

namespace p2 {

// --------------------------------------------------------------------------- optimisation level
// Compile jobs: every hardware thread but two (the measures below: 14 jobs on 16 threads).
static int build_jobs() {
  unsigned n = std::thread::hardware_concurrency();
  return std::max(2, (n ? (int)n : 8) - 2);
}

// Default compile times (s) per game and level at 14 jobs, scaled to this machine's jobs, replaced by
// the last measured one (cache/compile_times.json). -O2 measured with recomp v1.2 (2026-12-07, 14 jobs):
// IS 22 min, EP 28 min (v1.1: 12 and 15 min); -Og and -O1 are estimates.
static const int kCompileEstimate[2][3] = {{540, 860, 1350}, {650, 1080, 1650}};

std::string opt_flag(int level) { return level == 1 ? "1" : level == 2 ? "2" : "g"; }

// Level of the last configure of the build folder (CMakeCache.txt), "" if unknown.
static std::string cache_opt_flag(GameId g) {
  std::string c;
  if (!read_file(recomp().build_dir(g) / "CMakeCache.txt", c)) return "";
  std::smatch m;
  static const std::regex re(R"(PSPRECOMP_GENERATED_OPT_LEVEL:\w+=([0-3g]))");
  return std::regex_search(c, m, re) ? m[1].str() : "";
}

// .p2launcher-code = "<code hash> O<level>". Without a level (older launchers) or with "O?" (adopted
// exe), the level is read from the build's CMakeCache; failing that, older markers mean -Og and
// "?" stays unknown (never rebuilt for its level).
static void read_marker(GameId g, std::string* code, std::string* flag) {
  std::string m;
  read_file(recomp().build_dir(g) / "bin" / ".p2launcher-code", m);
  m = trim(m);
  size_t sp = m.find(" O");
  *code = trim(m.substr(0, sp));
  *flag = code->empty() ? "" : sp == std::string::npos ? "" : trim(m.substr(sp + 2));
  if (code->empty() || (!flag->empty() && *flag != "?")) return;
  std::string c = cache_opt_flag(g);
  if (!c.empty()) *flag = c;
  else if (flag->empty()) *flag = "g";
}

std::string built_opt_flag(GameId g) {
  if (!recomp().ok() || !recomp().built(g)) return "";
  std::string code, flag;
  read_marker(g, &code, &flag);
  return flag.empty() ? "?" : flag;
}

static nlohmann::json compile_times() {
  std::string t;
  nlohmann::json j;
  if (read_file(paths().cache() / "compile_times.json", t)) j = nlohmann::json::parse(t, nullptr, false);
  return j.is_object() ? j : nlohmann::json::object();
}

int compile_estimate_s(GameId g, int level) {
  level = std::clamp(level, 0, 2);
  auto j = compile_times();
  std::string k = std::string(gid_str(g)) + "_O" + opt_flag(level);
  if (j.contains(k) && j[k].is_number_integer() && j[k].get<int>() > 0) return j[k].get<int>();
  return kCompileEstimate[g == GameId::EP ? 1 : 0][level] * 14 / build_jobs();
}

static void record_compile_time(GameId g, const std::string& flag, int secs) {
  auto j = compile_times();
  j[std::string(gid_str(g)) + "_O" + flag] = secs;
  write_file_atomic(paths().cache() / "compile_times.json", j.dump(1));
}

std::string patch_version(const Patch& p) {
  if (p.tool == "ep-build" && !p.base.empty()) {
    const Patch* b = find_patch(p.base);
    return (b ? b->sha256.substr(0, 16) : std::string("?")) + "+fr" + epfr_stamp().substr(0, 16);
  }
  return p.sha256.substr(0, 16);
}

bool variant_outdated(GameId g) {
  const Variant* v = store().st(g).cur();
  const Patch* p = v ? find_patch(v->patch) : nullptr;
  if (!p) return false;
  std::string want = patch_version(*p);
  return !want.empty() && variant_patch_version(u8path(v->dir)) != want;
}

bool exe_matches_variant(GameId g, const fs::path& dir) {
  if (!recomp().ok() || !recomp().built(g)) return true;  // nothing to compare: game_status handles it
  std::string built, flag;
  read_marker(g, &built, &flag);
  std::string code = elf_code_hash(dir / "EBOOT.ELF");
  return built.empty() || code.empty() || built == code;
}

long long now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

double PrepareJob::progress() const {
  double total = 0, sum = 0;
  for (double w : kWeights) total += w;
  if (setup.load()) return std::clamp(step_progress.load(), 0.0, 1.0);
  int s = step.load();
  for (int i = 0; i < s && i < kSteps; ++i) sum += kWeights[i];
  if (s < kSteps) sum += kWeights[s] * std::clamp(step_progress.load(), 0.0, 1.0);
  return done && ok ? 1.0 : sum / total;
}

void PrepareJob::add_log(const std::string& line) {
  std::lock_guard lk(mu);
  log.push_back(line);
  while (log.size() > 200) log.pop_front();
}

std::string PrepareJob::last_log(int n) {
  std::lock_guard lk(mu);
  std::string out;
  int start = std::max(0, (int)log.size() - n);
  for (int i = start; i < (int)log.size(); ++i) out += log[i] + "\n";
  return out;
}

fs::path variant_dir(GameId g, const std::string& patch_id) {
  const Patch* p = find_patch(patch_id);
  std::string code = p ? lower(p->code) : "vo";
  if (p && p->original()) code = "vo";
  return paths().build() / gid_str(g) / code;
}

bool download_file(const std::string& url, const fs::path& out, const bool* cancel,
                   const std::function<void(double)>& progress, std::string* err) {
  std::error_code ec;
  fs::create_directories(out.parent_path(), ec);
  fs::path part = out;
  part += L".part";
  ProcOptions o;
  o.cancel = cancel;
  std::regex pct(R"(([0-9]+(\.[0-9])?)%)");
  auto r = run_process({"curl.exe", "-L", "--fail", "--progress-bar", "-o", pathstr(part), url}, o,
                       [&](const std::string& l) {
                         std::smatch m;
                         if (std::regex_search(l, m, pct) && progress) progress(std::stod(m[1].str()) / 100.0);
                       });
  if (!r.started || r.exit_code != 0) {
    if (err) *err = "curl exit " + std::to_string(r.exit_code);
    fs::remove(part, ec);
    return false;
  }
  fs::rename(part, out, ec);
  return !ec;
}

static fs::path find_tool(const std::string& name) {
  std::error_code ec;
  const RecompInfo& r = recomp();
  std::vector<fs::path> c;
  if (r.ok()) c.push_back(r.root / name);
  if (!r.msys.empty()) {
    c.push_back(r.msys / "ucrt64" / "bin" / name);
    c.push_back(r.msys / "usr" / "bin" / name);
  }
  c.push_back(paths().exe_dir / "tools" / name);
  c.push_back(paths().data / "tools" / name);
  for (auto& p : c)
    if (fs::exists(p, ec)) return p;
  wchar_t buf[MAX_PATH];
  if (SearchPathW(nullptr, widen(name).c_str(), nullptr, MAX_PATH, buf, nullptr)) return fs::path(buf);
  return {};
}

// Cached download of a patch file, checked against the catalogue's sha256. Returns an error key.
static std::string fetch_patch(PrepareJob& job, const Patch& p, bool allow_download, double share, fs::path* out) {
  std::error_code ec;
  fs::path pfile = paths().cache() / "patches" / p.file;
  std::string have;
  if (fs::exists(pfile, ec)) hash_file(pfile, nullptr, &have);
  if (have != p.sha256) {
    if (!allow_download) return "e_needdl";
    job.add_log("Download " + p.url);
    std::string err;
    if (!download_file(p.url, pfile, &job.cancel, [&](double v) { job.step_progress = v * share; }, &err))
      return job.cancel ? "w_cancelled" : "e_download";
    hash_file(pfile, nullptr, &have);
    if (have != p.sha256) {
      fs::remove(pfile, ec);
      return "e_patchhash";
    }
  }
  job.add_log("SHA-256 OK " + have.substr(0, 12) + "…");
  *out = pfile;
  return {};
}

struct Runner {
  PrepareJob& job;
  ProcOptions base;
  bool run(const std::vector<std::string>& argv, const std::function<void(const std::string&)>& extra = {}) {
    job.add_log("$ " + argv[0].substr(argv[0].find_last_of("/\\") + 1) + (argv.size() > 1 ? " " + argv[1] : ""));
    ProcOptions o = base;
    o.cancel = &job.cancel;
    auto r = run_process(argv, o, [&](const std::string& l) {
      job.add_log(l);
      if (extra) extra(l);
    });
    if (job.cancel) {
      job.error = "w_cancelled";
      return false;
    }
    if (!r.started || r.exit_code != 0) {
      job.error = argv[0].substr(argv[0].find_last_of("/\\") + 1) + " exit " + std::to_string(r.exit_code);
      return false;
    }
    return true;
  }
};

bool run_prepare(PrepareJob& job, const PrepareRequest& req) {
  job.started_ms = now_ms();
  auto fail = [&](const std::string& e, int code = 1) {
    if (job.error.empty()) job.error = e;
    job.exit_code = code;
    job.done = true;
    job.ok = false;
    job.add_log("error: " + job.error);
    return false;
  };
  if (std::string e = ensure_toolchain(job, req.allow_download); !e.empty())
    return fail(e, e == "w_cancelled" || e == "e_norecomp" || e == "e_nomsys" ? 1 : 14);
  job.started_ms = now_ms();  // the ETA covers the preparation itself
  const RecompInfo& rc = recomp();
  if (!rc.ok()) return fail("e_norecomp");
  GameId g = req.game;
  const Patch* patch = find_patch(req.patch_id);
  if (!patch) return fail("unknown patch " + req.patch_id);
  std::error_code ec;

  fs::path out;
  std::string code_hash;
  DiscInfo info;
  std::string sha1;
  ProcOptions base;
  base.path_prepend = rc.msys_path();
  if (!req.existing_dir.empty()) {
    out = req.existing_dir;
    code_hash = elf_code_hash(out / "EBOOT.ELF");
    if (code_hash.empty()) return fail("e_verify");
    job.result_dir = pathstr(out);
    job.add_log("Rebuild for " + pathstr(out));
  } else {
    // 0. verify the image ----------------------------------------------------------
    job.step = 0;
    job.step_progress = 0;
    job.add_log("Image: " + pathstr(req.image));
    info = inspect_disc(req.image);
    if (!info.ok) return fail(info.error.empty() ? "w_unknown" : info.error, 10);
    job.add_log("DISC_ID " + info.disc_id + " · " + info.title);
    if (info.game != (int)g) return fail("e_wronggame", 10);
    if (!patch->editions.empty() &&
        std::find(patch->editions.begin(), patch->editions.end(), info.disc_id) == patch->editions.end())
      return fail("e_wrongedition", 11);
    if (!patch->requires_sha1.empty() && info.format == "ISO") {
      if (!req.known_sha1.empty()) {
        sha1 = req.known_sha1;  // hashed by the wizard's detection step: compare it, do not read the image twice
      } else if (!req.skip_hash) {
        if (!hash_file(req.image, &sha1, nullptr, [&](double p) {
              job.step_progress = p;
              return !job.cancel;
            }))
          return fail(job.cancel ? "w_cancelled" : "hash failed");
      }
      if (!sha1.empty()) {
        job.add_log("SHA-1 " + sha1);
        if (lower(sha1) != lower(patch->requires_sha1)) return fail("e_wrongdump", 11);
      }
    }

    // 1. patch (or plain copy / CSO conversion) --------------------------------------
    job.step = 1;
    job.step_progress = 0;
    out = variant_dir(g, req.patch_id);
    fs::path work = out.parent_path() / (pathstr(out.filename()) + ".partial");
    fs::remove_all(work, ec);  // leftovers of an interrupted run
    fs::create_directories(work / "ms0" / "PSP" / "SAVEDATA", ec);
    fs::path disc = work / "disc.iso";
    fs::path source_iso = req.image;
    if (info.format == "CSO" || info.format == "CHD") {
      auto d = open_disc(req.image, nullptr);
      fs::path plain = work / "source.iso";
      std::string err;
      if (!d || !convert_to_iso(*d, plain, [&](double p) { job.step_progress = p * (patch->original() ? 1 : .3); return !job.cancel; }, &err))
        return fail(job.cancel ? "w_cancelled" : err);
      source_iso = plain;
    }
    Runner run{job, base};
    if (patch->original()) {
      if (source_iso != req.image) fs::rename(source_iso, disc, ec);
      else if (!hardlink_or_copy(req.image, disc, &job.error)) return fail(job.error);
    } else if (patch->tool == "xdelta") {
      fs::path pfile;
      std::string e = fetch_patch(job, *patch, req.allow_download, .5, &pfile);
      if (!e.empty()) return fail(e);
      fs::path xd = find_tool("xdelta3.exe");
      if (xd.empty()) return fail("e_noxdelta");
      job.step_progress = .6;
      if (!run.run({pathstr(xd), "-d", "-f", "-s", pathstr(source_iso), pathstr(pfile), pathstr(disc)})) return fail("");
      if (source_iso != req.image) fs::remove(source_iso, ec);
    } else if (patch->tool == "ep-build") {
      // EP: the English patch is a set of vcdiff files plus the decryption keys, applied by our
      // Python pipeline (ep-fr/build_ep.py); the French layer goes on top of it.
      const Patch* en = patch->base.empty() ? patch : find_patch(patch->base);
      if (!en) return fail("unknown patch " + patch->base);
      fs::path zip;
      std::string e = fetch_patch(job, *en, req.allow_download, .2, &zip);
      if (!e.empty()) return fail(e);
      fs::path py = find_python();
      if (py.empty()) return fail("e_nopython");
      std::string err;
      fs::path tools = extract_epfr(&err);
      if (tools.empty()) return fail(err);
      std::vector<std::string> argv = {pathstr(py), "-I", "-B", pathstr(tools / "build_ep.py"), "--iso", pathstr(source_iso),
                                       "--en-zip", pathstr(zip), "--work", pathstr(work / "epbuild"), "--out", pathstr(disc)};
      if (!patch->base.empty()) {
        fs::path text = epfr_text_dir(tools);
        job.add_log("French text: " + pathstr(text));
        argv.push_back("--fr");
        argv.push_back(pathstr(text));
      }
      bool wrong = false;
      std::string missing;  // "e_nopillow" / "e_nofonts": the French text images cannot be drawn
      std::regex prog(R"(^progress ([0-9.]+) )");
      ProcOptions po = base;
      po.env["PYTHONIOENCODING"] = "utf-8";
      Runner pr{job, po};
      bool ok = pr.run(argv, [&](const std::string& l) {
        std::smatch m;
        if (std::regex_search(l, m, prog)) job.step_progress = .2 + .8 * std::stod(m[1].str());
        if (l.rfind("wrong-input", 0) == 0) wrong = true;
        if (l.rfind("missing-pillow", 0) == 0) missing = "e_nopillow";
        if (l.rfind("missing-fonts", 0) == 0) missing = "e_nofonts";
      });
      fs::remove_all(work / "epbuild", ec);
      if (source_iso != req.image) fs::remove(source_iso, ec);
      if (!ok) {
        if (wrong) { job.error.clear(); return fail("e_wronggame", 10); }
        if (!missing.empty()) { job.error.clear(); return fail(missing); }
        return fail("");
      }
    } else {
      return fail("e_patchtool");
    }
    job.step_progress = 1;

    // 2. EBOOT -----------------------------------------------------------------------
    job.step = 2;
    {
      auto d = open_disc(disc, nullptr);
      std::string sfo, eboot;
      if (!d || !d->read_file("/PSP_GAME/PARAM.SFO", sfo) || !d->read_file("/PSP_GAME/SYSDIR/EBOOT.BIN", eboot))
        return fail("w_notpsp");
      fs::create_directories(work / "psp_game" / "sysdir", ec);
      write_file_atomic(work / "psp_game" / "param.sfo", sfo);
      write_file_atomic(work / "psp_game" / "sysdir" / "eboot.bin", eboot);
      if (eboot.compare(0, 4, "\x7f" "ELF") == 0) {
        write_file_atomic(work / "EBOOT.ELF", eboot);
        job.add_log("EBOOT.BIN is plaintext ELF");
      } else {
        fs::path dec = find_tool("pspdecrypt.exe");
        if (dec.empty()) return fail("e_encrypted");
        if (!run.run({pathstr(dec), "-o", pathstr(work / "EBOOT.ELF"), pathstr(work / "psp_game" / "sysdir" / "eboot.bin")}))
          return fail("");
      }
    }
    code_hash = elf_code_hash(work / "EBOOT.ELF");
    job.add_log("EBOOT code " + code_hash.substr(0, 12) + "…");
    job.step_progress = 1;

    // swap the finished folder in place; saves of a previous preparation are kept (they stay in the old
    // folder until the new one is in place, so a failed rename never loses them)
    if (!fs::exists(out / "ms0", ec)) {
      // new folder (e.g. a patch update of an adopted folder): copy the saves of the variant with
      // the same patch, which is left as it is
      for (const Variant& v : store().st(g).variants) {
        fs::path from = u8path(v.dir) / "ms0";
        if (v.patch != req.patch_id || fs::equivalent(u8path(v.dir), out, ec) || !fs::exists(from, ec)) continue;
        fs::copy(from, work / "ms0", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        job.add_log("Saves copied from " + v.dir + (ec ? " (" + ec.message() + ")" : ""));
        ec.clear();
        break;
      }
    }
    fs::path old = out.parent_path() / (pathstr(out.filename()) + ".old");
    fs::remove_all(old, ec);
    bool had_old = fs::exists(out, ec);
    if (had_old) {
      fs::rename(out, old, ec);
      if (ec) return fail("rename: " + ec.message());
    }
    fs::rename(work, out, ec);
    if (ec) {
      std::string why = ec.message();
      if (had_old) fs::rename(old, out, ec);  // put the previous folder (and its saves) back
      return fail("rename: " + why);
    }
    if (had_old) {
      if (fs::exists(old / "ms0", ec)) {
        fs::remove_all(out / "ms0", ec);
        fs::rename(old / "ms0", out / "ms0", ec);
      }
      if (ec) job.add_log("Saves kept in " + pathstr(old) + " (" + ec.message() + ")");
      else fs::remove_all(old, ec);
    }
    write_variant_marker(out, req.patch_id, patch ? patch_version(*patch) : "");
    job.add_log("Manifest (verify files)");
    if (!write_manifest(out, [&](double p) { return !job.cancel; })) return fail(job.cancel ? "w_cancelled" : "manifest");
    job.result_dir = pathstr(out);
    if (req.stage_only) {
      job.add_log("Staged: " + pathstr(out));
      job.step = PrepareJob::kSteps;
      job.ok = true;
      job.done = true;
      return true;
    }
  }
  // 3-5. recompile if the code changed ----------------------------------------------
  fs::path marker = rc.build_dir(g) / "bin" / ".p2launcher-code";
  std::string built_code, built_flag;
  read_marker(g, &built_code, &built_flag);
  std::string flag = opt_flag(store().cfg(g).get("l_optlevel"));
  bool have_exe = rc.built(g);
  bool need = req.force_rebuild || !have_exe ||
              (!built_code.empty() && (built_code != code_hash || (built_flag != "?" && built_flag != flag)));
  if (have_exe && built_code.empty() && !req.force_rebuild) write_file_atomic(marker, code_hash + " O?");  // adopt
  ProcOptions bo = base;
  bo.cwd = rc.source();
  std::string ccache = getenv_str("CCACHE_DIR");
  bo.env["CCACHE_DIR"] = ccache.empty() ? pathstr(rc.root.parent_path() / ".ccache") : ccache;
  Runner br{job, bo};
  std::string bdir = pathstr(rc.build_dir(g));
  std::string ucrt = rc.msys.empty() ? "" : pathstr(rc.msys / "ucrt64");
  std::vector<std::string> cfg = {"cmake", "-S", pathstr(rc.source()), "-B", bdir, "-G", "Ninja",
                                  "-DCMAKE_BUILD_TYPE=Release", std::string("-DPSPRECOMP_PROFILE=") + gid_profile(g),
                                  "-DPSPRECOMP_GENERATED_OPT_LEVEL=" + flag,
                                  "-DPSPRECOMP_GENERATED_JOBS=" + std::to_string(build_jobs()),
                                  "-DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=ON", "-DPSPRECOMP_BUILD_RECOMPILER_GUI=OFF",
                                  "-DCMAKE_PREFIX_PATH=" + ucrt};
  std::regex ninja(R"(^\[([0-9]+)/([0-9]+)\])");
  if (need) {
    if (rc.msys.empty()) return fail("e_nomsys");
    job.add_log("Recompiling with -O" + flag);
    long long t_build = now_ms();
    job.step = 3;
    job.step_progress = 0;
    if (!br.run(cfg)) return fail("");
    if (!br.run({"cmake", "--build", bdir, "--target", "psp_analyze", "psp_recomp", "-j", std::to_string(build_jobs())})) return fail("");
    job.step_progress = .1;
    fs::path prof = rc.profile_dir(g);
    fs::create_directories(prof / "analysis", ec);
    fs::create_directories(prof / "generated", ec);
    if (!br.run({pathstr(rc.build_dir(g) / "psp_analyze.exe"), pathstr(out / "EBOOT.ELF"),
                 pathstr(prof / "analysis" / "report.json")}))
      return fail("");
    long long t0 = now_ms();
    std::regex funcs(R"(([0-9]{3,})\s*(/|of)\s*([0-9]{3,}))");
    if (!br.run({pathstr(rc.build_dir(g) / "psp_recomp.exe"), pathstr(out / "EBOOT.ELF"), "--auto",
                 pathstr(prof / "generated")},
                [&](const std::string& l) {
                  std::smatch m;
                  if (std::regex_search(l, m, funcs)) {
                    job.funcs_done = std::stoll(m[1]);
                    job.funcs_total = std::stoll(m[3]);
                  }
                  job.step_progress = std::min(.95, .1 + (now_ms() - t0) / 50000.0);
                }))
      return fail("");
    job.step = 4;
    job.step_progress = 0;
    if (!br.run(cfg)) return fail("");
    if (!br.run({"cmake", "--build", bdir, "--target", "Yakumo", "-j", std::to_string(build_jobs())}, [&](const std::string& l) {
          std::smatch m;
          if (std::regex_search(l, m, ninja)) {
            double a = std::stod(m[1]), b = std::stod(m[2]);
            job.step_progress = b > 0 ? a / b : 0;
            job.funcs_done = (long long)a;
            job.funcs_total = (long long)b;
          }
        }))
      return fail("");
    write_file_atomic(marker, code_hash + " O" + flag);
    record_compile_time(g, flag, (int)((now_ms() - t_build) / 1000));
  } else {
    job.add_log("p2 exe already built for this code: no recompilation");
  }
  job.step = 5;
  job.step_progress = 0;
  ProcOptions so = game_env(g);
  Runner sr{job, so};
  bool smoke_ok = false;
  sr.run({pathstr(rc.exe(g)), "--smoke"}, [&](const std::string& l) {
    if (l.find("smoke OK") != std::string::npos) smoke_ok = true;
  });
  if (!smoke_ok) {
    if (!job.error.empty()) job.add_log(job.error);  // e.g. "<exe> exit N": kept in the log, the player gets the translated message
    job.error.clear();
    return fail("e_smoke");
  }
  job.error.clear();
  job.step_progress = 1;
  job.step = PrepareJob::kSteps;

  // register the variant (store is touched only here, once the work is done)
  GameState& st = store().st(g);
  if (req.existing_dir.empty()) {
    st.iso = pathstr(req.image);
    st.disc_id = info.disc_id;
    st.iso_size = info.size;
    if (!sha1.empty()) st.iso_sha1 = sha1;
  }
  std::string dir = pathstr(fs::weakly_canonical(out));
  int idx = -1;
  for (size_t i = 0; i < st.variants.size(); ++i)
    if (st.variants[i].dir == dir) idx = (int)i;
  if (idx < 0) {
    st.variants.push_back({dir, req.patch_id});
    idx = (int)st.variants.size() - 1;
  }
  st.variants[idx].patch = req.patch_id;
  st.active = idx;
  store().save_games();
  write_file_atomic(paths().build() / "prepared.ok", "ok\n");
  job.ok = true;
  job.done = true;
  return true;
}

void start_prepare(std::shared_ptr<PrepareJob> job, PrepareRequest req) {
  std::thread([job, req] { run_prepare(*job, req); }).detach();
}

}  // namespace p2
