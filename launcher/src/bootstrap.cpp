#include "bootstrap.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <nlohmann/json.hpp>
#include <regex>

#include "paths.h"
#include "recomp.h"
#include "settings.h"
#include "sha.h"

// upstream/fixes, embedded by launcher/CMakeLists.txt
#define P2_FIX(sym) extern "C" const char p2a_##sym[], p2a_##sym##_end[];
P2_FIX(fix_d3d11_gpu_cpp)
P2_FIX(fix_discord_rpc_cpp)
P2_FIX(fix_prompt_glyphs_cpp)
P2_FIX(fix_sdl_gpu_cpp)
P2_FIX(fix_sdl_host_cpp)
P2_FIX(fix_sdl_host_hpp)
P2_FIX(fix_texture_pack_cpp)
P2_FIX(fix_texture_pack_hpp)
#undef P2_FIX

namespace p2 {

namespace {

struct Fix {
  const char* path;  // relative to source/
  const char* begin;
  const char* end;
};
#define F(file, sym) {"profiles/p2_common/host/" file, p2a_##sym, p2a_##sym##_end}
const Fix kFixes[] = {
    F("p2_d3d11_gpu.cpp", fix_d3d11_gpu_cpp),     F("p2_discord_rpc.cpp", fix_discord_rpc_cpp),
    F("p2_prompt_glyphs.cpp", fix_prompt_glyphs_cpp), F("p2_sdl_gpu.cpp", fix_sdl_gpu_cpp),
    F("p2_sdl_host.cpp", fix_sdl_host_cpp),       F("p2_sdl_host.hpp", fix_sdl_host_hpp),
    F("p2_texture_pack.cpp", fix_texture_pack_cpp), F("p2_texture_pack.hpp", fix_texture_pack_hpp),
};
#undef F

const char* kInstalled = ".p2launcher-installed";  // in a recomp the launcher installed itself
const char* kFixStamp = ".p2launcher-fixes";
const char* kMsysReady = ".p2launcher-ready";

const nlohmann::json& pin() {
  static const nlohmann::json j = nlohmann::json::parse(asset("upstream"), nullptr, false);
  return j;
}

std::string fixes_stamp() {
  Sha256 s;
  for (auto& f : kFixes) {
    s.update(f.path, strlen(f.path));
    s.update(f.begin, size_t(f.end - f.begin));
  }
  return s.hex();
}

std::string sha256_of(const fs::path& p) {
  std::string h;
  hash_file(p, nullptr, &h);
  return h;
}

fs::path system_tool(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  UINT n = GetSystemDirectoryW(buf, MAX_PATH);
  return n ? fs::path(std::wstring(buf, n)) / name : fs::path(name);
}

// Download with resume (curl -C -) into <out>.part, then SHA-256 and size check. Keeps the .part on
// a network failure so the next run continues it.
std::string fetch(PrepareJob& job, const std::string& url, const fs::path& out, const std::string& sha,
                  uint64_t size, double lo, double hi) {
  std::error_code ec;
  if (fs::exists(out, ec) && sha256_of(out) == sha) return {};
  fs::create_directories(out.parent_path(), ec);
  fs::path part = out;
  part += L".part";
  if (fs::exists(part, ec) && fs::file_size(part, ec) >= size) fs::remove(part, ec);
  std::regex pct(R"(([0-9]+(\.[0-9])?)%)");
  for (int attempt = 0; attempt < 2; ++attempt) {
    job.add_log("Download " + url);
    uint64_t have = fs::exists(part, ec) ? fs::file_size(part, ec) : 0;
    double base = size ? double(have) / double(size) : 0;
    ProcOptions o;
    o.cancel = &job.cancel;
    auto r = run_process({"curl.exe", "-L", "--fail", "--retry", "3", "--retry-delay", "2", "-C", "-",
                          "--progress-bar", "-o", pathstr(part), url},
                         o, [&](const std::string& l) {
                           std::smatch m;
                           if (std::regex_search(l, m, pct)) {
                             double v = base + (1 - base) * std::stod(m[1].str()) / 100.0;
                             job.step_progress = lo + (hi - lo) * std::clamp(v, 0.0, 1.0);
                           }
                         });
    if (job.cancel) return "w_cancelled";
    if (r.started && r.exit_code == 0) break;
    job.add_log("curl exit " + std::to_string(r.exit_code));
    // 33: server refused the range, 36: bad resume offset, 22 (--fail) on 416: start again
    if (attempt == 0 && (r.exit_code == 33 || r.exit_code == 36 || r.exit_code == 22) && have > 0) {
      fs::remove(part, ec);
      continue;
    }
    return "e_setupnet";
  }
  if (sha256_of(part) != sha) {
    fs::remove(part, ec);
    job.add_log("SHA-256 mismatch: " + url);
    return "e_setuphash";
  }
  fs::remove(out, ec);
  fs::rename(part, out, ec);
  if (ec) return "e_setup";
  job.add_log("SHA-256 OK " + sha.substr(0, 12) + "…");
  return {};
}

// Writes the embedded fixes over the recomp sources. check_originals: first install, every file
// must be the pinned upstream one.
std::string apply_fixes(PrepareJob& job, const fs::path& root, bool check_originals) {
  const auto& want = pin().value("fixes", nlohmann::json::object());
  for (auto& f : kFixes) {
    fs::path p = root / "source" / u8path(f.path);
    if (check_originals) {
      std::string h = sha256_of(p);
      if (!want.contains(f.path) || h != want[f.path].get<std::string>()) {
        job.add_log("Unexpected upstream file: " + std::string(f.path) + " " + h.substr(0, 12));
        return "e_setuphash";
      }
    }
    if (!write_file_atomic(p, std::string_view(f.begin, size_t(f.end - f.begin)))) return "e_setup";
  }
  write_file_atomic(root / kFixStamp, fixes_stamp() + "\n");
  job.add_log("Launcher fixes applied (" + std::to_string(std::size(kFixes)) + " files)");
  return {};
}

std::string install_recomp(PrepareJob& job) {
  const auto& j = pin();
  std::error_code ec;
  fs::path dest = bundled_recomp_dir();
  fs::path zip = paths().cache() / "recomp" / j.value("asset", "recomp.zip");
  std::string e = fetch(job, j.value("url", ""), zip, j.value("sha256", ""), j.value("size", (uint64_t)0), 0, .8);
  if (!e.empty()) return e;
  fs::path tmp = dest.parent_path() / ".partial";
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  job.add_log("Extracting " + pathstr(zip.filename()));
  ProcOptions o;
  o.cancel = &job.cancel;
  auto r = run_process({pathstr(system_tool(L"tar.exe")), "-xf", pathstr(zip), "-C", pathstr(tmp)}, o,
                       [&](const std::string& l) { job.add_log(l); });
  if (job.cancel) return "w_cancelled";
  if (!r.started || r.exit_code != 0) return "e_setup";
  job.step_progress = .9;
  // the zip holds one top folder (Persona2-PSP-Recompiler-v1.1-win64) with source/
  fs::path top;
  for (auto& d : fs::directory_iterator(tmp, ec))
    if (fs::is_directory(d.path() / "source", ec)) top = d.path();
  if (top.empty()) return "e_setup";
  std::string fe = apply_fixes(job, top, true);
  if (!fe.empty()) return fe;
  write_file_atomic(top / kInstalled, j.value("repo", "") + " " + j.value("tag", "") + "\n");
  fs::remove_all(dest, ec);
  fs::rename(top, dest, ec);
  if (ec) return "e_setup";
  fs::remove_all(tmp, ec);
  job.add_log("Recomp installed in " + pathstr(dest));
  return {};
}

// pacman -S list, as written in the ready stamp: a later launcher with more packages runs pacman again.
std::string msys_packages() {
  std::string s;
  for (auto& p : pin()["msys2"].value("packages", nlohmann::json::array())) s += p.get<std::string>() + " ";
  return trim(s);
}

std::string install_msys(PrepareJob& job) {
  const auto& m = pin()["msys2"];
  std::error_code ec;
  fs::path dest = bundled_msys_dir();
  fs::path bash = dest / "usr" / "bin" / "bash.exe";
  if (!fs::exists(bash, ec)) {
    auto sp = fs::space(paths().data, ec);
    if (!ec && sp.available < 4ull * 1024 * 1024 * 1024) return "e_space";
    fs::path sfx = paths().cache() / "msys2" / u8path(m.value("url", "").substr(m.value("url", "").find_last_of('/') + 1));
    std::string e = fetch(job, m.value("url", ""), sfx, m.value("sha256", ""), m.value("size", (uint64_t)0), 0, .1);
    if (!e.empty()) return e;
    fs::path tmp = paths().data / ".msys64.partial";
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    job.add_log("Extracting MSYS2");
    ProcOptions o;
    o.cancel = &job.cancel;
    auto r = run_process({pathstr(sfx), "-y", "-o" + pathstr(tmp) + "\\"}, o, [](const std::string&) {});
    if (job.cancel) return "w_cancelled";
    if (!r.started || r.exit_code != 0 || !fs::exists(tmp / "msys64" / "usr" / "bin" / "bash.exe", ec)) {
      job.add_log("MSYS2 extraction exit " + std::to_string(r.exit_code));
      return "e_setup";
    }
    fs::remove_all(dest, ec);
    fs::rename(tmp / "msys64", dest, ec);
    if (ec) return "e_setup";
    fs::remove_all(tmp, ec);
  }
  job.step_progress = .15;
  ProcOptions o;
  o.cancel = &job.cancel;
  o.env["MSYSTEM"] = "UCRT64";
  o.env["CHERE_INVOKING"] = "1";
  o.env["MSYS2_PATH_TYPE"] = "minimal";
  o.env["LANG"] = "C.UTF-8";
  o.env["LC_ALL"] = "C.UTF-8";
  o.cwd = dest;
  // HOME inside MSYS2: never the player's profile, and a missing one triggers MSYS2's first-start setup
  o.env["HOME"] = pathstr(dest / "home" / "p2launcher");
  // first start (keys, /home), two full updates (the first one may only update the core), packages
  std::string pkgs = msys_packages();
  struct Step {
    const char* what;
    std::string cmd;
    double lo, hi, secs;
  } steps[] = {
      {"MSYS2 first start",
       "[ -d /etc/pacman.d/gnupg ] || { pacman-key --init && pacman-key --populate msys2; } && gpgconf --kill all; exit 0",
       .15, .25, 15},
      {"MSYS2 update (1/2)", "pacman -Syuu --noconfirm --disable-download-timeout", .25, .32, 10},
      {"MSYS2 update (2/2)", "pacman -Syuu --noconfirm --disable-download-timeout", .32, .40, 15},
      {"Build packages", "pacman -S --needed --noconfirm --disable-download-timeout " + pkgs + " && gpgconf --kill all",
       .40, .99, 150},
  };
  std::regex nn(R"(\(\s*([0-9]+)/([0-9]+)\))");
  for (auto& s : steps) {
    job.add_log(std::string("$ ") + s.what);
    auto t0 = std::chrono::steady_clock::now();
    double best = 0;
    auto r = run_process({pathstr(bash), "-lc", s.cmd}, o, [&](const std::string& l) {
      job.add_log(l);
      double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      double v = std::min(.9, secs / s.secs);
      std::smatch mm;
      if (std::regex_search(l, mm, nn) && std::stod(mm[2]) > 0) v = std::max(v, std::stod(mm[1]) / std::stod(mm[2]) * .95);
      best = std::max(best, v);
      job.step_progress = s.lo + (s.hi - s.lo) * best;
    });
    if (job.cancel) return "w_cancelled";
    if (!r.started || r.exit_code != 0) {
      job.add_log(std::string(s.what) + " exit " + std::to_string(r.exit_code));
      return "e_setupnet";
    }
  }
  if (!msys_complete(dest)) return "e_setup";
  write_file_atomic(dest / kMsysReady, pkgs + "\n");
  job.add_log("MSYS2 ready in " + pathstr(dest));
  return {};
}

}  // namespace

fs::path bundled_recomp_dir() { return paths().data / "recomp" / pin().value("folder", "Persona2-Recompiler-v1.1"); }
fs::path bundled_msys_dir() { return paths().data / "msys64"; }

bool msys_complete(const fs::path& m) {
  std::error_code ec;
  for (auto rel : {L"ucrt64/bin/g++.exe", L"ucrt64/bin/cmake.exe", L"ucrt64/bin/ninja.exe", L"ucrt64/bin/python.exe",
                   L"ucrt64/include/SDL3/SDL.h", L"ucrt64/include/libavcodec/avcodec.h", L"usr/bin/xdelta3.exe"})
    if (!fs::exists(m / rel, ec)) return false;
  return true;
}

std::string ensure_toolchain(PrepareJob& job, bool allow_download) {
  std::error_code ec;
  RecompInfo r = recomp();
  fs::path own_root = bundled_recomp_dir(), own_msys = bundled_msys_dir();
  std::string stamp;
  bool own_msys_ready = read_file(own_msys / kMsysReady, stamp) && trim(stamp) == msys_packages() && msys_complete(own_msys);
  bool need_recomp = !r.ok();
  bool ours = need_recomp || fs::exists(r.root / kInstalled, ec);
  // No MSYS2 at all, or our recomp with an incomplete one. A player's own setup is left as it is.
  bool need_msys = !own_msys_ready && (r.msys.empty() || (ours && !msys_complete(r.msys)));
  // our recomp, but fixes from an older launcher
  bool refix = r.ok() && fs::exists(r.root / kInstalled, ec) &&
               (!read_file(r.root / kFixStamp, stamp) || trim(stamp) != fixes_stamp());
  if (!need_recomp && !need_msys && !refix) return {};
  if (!allow_download && (need_recomp || need_msys)) return need_recomp ? "e_norecomp" : "e_nomsys";
  if (need_recomp) {
    job.setup = 1;
    job.step_progress = 0;
    std::string e = install_recomp(job);
    if (!e.empty()) return e;
  } else if (refix) {
    job.setup = 1;
    std::string e = apply_fixes(job, r.root, false);
    if (!e.empty()) return e;
    for (GameId g : {GameId::IS, GameId::EP}) fs::remove(r.exe(g), ec);  // rebuilt on the next preparation
  }
  if (need_msys && !own_msys_ready) {
    job.setup = 2;
    job.step_progress = 0;
    std::string e = install_msys(job);
    if (!e.empty()) return e;
  }
  RecompInfo n = locate_recomp(store().launcher.recomp_dir);
  if (!n.ok()) return "e_setup";
  if (own_msys_ready && (n.msys.empty() || !msys_complete(n.msys))) n.msys = own_msys;
  recomp() = n;
  job.add_log("Recomp: " + pathstr(n.root) + " · MSYS2: " + pathstr(n.msys));
  job.setup = 0;
  job.step_progress = 0;
  return {};
}

}  // namespace p2
