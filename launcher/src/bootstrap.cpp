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
P2_FIX(fix11_d3d11_gpu_cpp)
P2_FIX(fix11_discord_rpc_cpp)
P2_FIX(fix11_prompt_glyphs_cpp)
P2_FIX(fix11_sdl_gpu_cpp)
P2_FIX(fix11_sdl_host_cpp)
P2_FIX(fix11_sdl_host_hpp)
P2_FIX(fix11_texture_pack_cpp)
P2_FIX(fix11_texture_pack_hpp)
P2_FIX(fix12_sdl_host_cpp)
P2_FIX(fix12_sdl_host_hpp)
#undef P2_FIX

namespace p2 {

namespace {

struct Fix {
  const char* version;  // recomp release the file belongs to
  const char* path;     // relative to source/
  const char* begin;
  const char* end;
};
#define F(ver, file, sym) {ver, "profiles/p2_common/host/" file, p2a_##sym, p2a_##sym##_end}
const Fix kFixes[] = {
    F("v1.1", "p2_d3d11_gpu.cpp", fix11_d3d11_gpu_cpp),
    F("v1.1", "p2_discord_rpc.cpp", fix11_discord_rpc_cpp),
    F("v1.1", "p2_prompt_glyphs.cpp", fix11_prompt_glyphs_cpp),
    F("v1.1", "p2_sdl_gpu.cpp", fix11_sdl_gpu_cpp),
    F("v1.1", "p2_sdl_host.cpp", fix11_sdl_host_cpp),
    F("v1.1", "p2_sdl_host.hpp", fix11_sdl_host_hpp),
    F("v1.1", "p2_texture_pack.cpp", fix11_texture_pack_cpp),
    F("v1.1", "p2_texture_pack.hpp", fix11_texture_pack_hpp),
    // v1.2 has every v1.1 fix upstream (PRs #4, #21-#24) except the F1-menu d-pad auto-repeat
    F("v1.2", "p2_sdl_host.cpp", fix12_sdl_host_cpp),
    F("v1.2", "p2_sdl_host.hpp", fix12_sdl_host_hpp),
};
#undef F

const char* kInstalled = ".p2launcher-installed";  // in a recomp the launcher installed itself
const char* kFixStamp = ".p2launcher-fixes";
const char* kMsysReady = ".p2launcher-ready";

const nlohmann::json& pin() {
  static const nlohmann::json j = nlohmann::json::parse(asset("upstream"), nullptr, false);
  return j;
}

// One pinned release of upstream.json ("versions"), or an empty object.
const nlohmann::json& release(const std::string& ver) {
  static const nlohmann::json none = nlohmann::json::object();
  const auto& v = pin().contains("versions") ? pin()["versions"] : none;
  return v.contains(ver) && v[ver].is_object() ? v[ver] : none;
}

std::string fixes_stamp(const std::string& ver) {
  Sha256 s;
  for (auto& f : kFixes) {
    if (ver != f.version) continue;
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
  if (size && fs::exists(part, ec) && fs::file_size(part, ec) >= size) fs::remove(part, ec);  // nothing left to resume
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
std::string apply_fixes(PrepareJob& job, const std::string& ver, const fs::path& root, bool check_originals) {
  const auto& want = release(ver).value("fixes", nlohmann::json::object());
  int n = 0;
  for (auto& f : kFixes) {
    if (ver != f.version) continue;
    ++n;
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
  write_file_atomic(root / kFixStamp, fixes_stamp(ver) + "\n");
  job.add_log("Launcher fixes for " + ver + " applied (" + std::to_string(n) + " files)");
  return {};
}

std::string install_recomp(PrepareJob& job, const std::string& ver) {
  const auto& j = release(ver);
  if (j.empty()) return "e_setup";
  std::error_code ec;
  fs::path dest = bundled_recomp_dir(ver);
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
  // v1.1: one top folder (Persona2-PSP-Recompiler-v1.1-win64) with source/; v1.2: source/ at the root
  fs::path top;
  if (fs::is_directory(tmp / "source", ec)) {
    top = dest.parent_path() / ".partial-root";
    fs::remove_all(top, ec);
    fs::rename(tmp, top, ec);
    if (ec) return "e_setup";
    tmp = top;
  } else {
    for (auto& d : fs::directory_iterator(tmp, ec))
      if (fs::is_directory(d.path() / "source", ec)) top = d.path();
  }
  if (top.empty()) return "e_setup";
  std::string fe = apply_fixes(job, ver, top, true);
  if (!fe.empty()) return fe;
  write_file_atomic(top / kInstalled, j.value("repo", "") + " " + j.value("tag", "") + "\n");
  fs::remove_all(dest, ec);
  fs::rename(top, dest, ec);
  if (ec) return "e_setup";
  if (tmp != top) fs::remove_all(tmp, ec);
  job.add_log("Recomp installed in " + pathstr(dest));
  return {};
}

// pacman -S list, as written in the ready stamp: a later launcher with more packages runs pacman again.
std::string msys_packages() {
  std::string s;
  if (!pin().contains("msys2")) return s;
  for (auto& p : pin().at("msys2").value("packages", nlohmann::json::array())) s += p.get<std::string>() + " ";
  return trim(s);
}

std::string install_msys(PrepareJob& job) {
  if (!pin().contains("msys2")) return "e_setup";
  const auto& m = pin().at("msys2");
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
      {"MSYS2 update (1/2)", "pacman -Syu --noconfirm --disable-download-timeout", .25, .32, 10},
      {"MSYS2 update (2/2)", "pacman -Syu --noconfirm --disable-download-timeout", .32, .40, 15},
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

std::vector<std::string> recomp_versions() {
  std::vector<std::string> v;
  if (pin().contains("versions"))
    for (auto& [k, _] : pin()["versions"].items()) v.push_back(k);
  auto num = [](const std::string& s) {  // "v1.10" > "v1.2": compare the numbers, not the letters
    std::vector<int> p;
    for (auto& t : split(s.substr(s.empty() ? 0 : (s[0] == 'v' ? 1 : 0)), '.')) p.push_back(std::atoi(t.c_str()));
    return p;
  };
  std::sort(v.begin(), v.end(), [&](const std::string& a, const std::string& b) { return num(a) > num(b); });  // newest first
  return v;
}
std::string default_recomp_version() { return pin().value("default", "v1.1"); }
bool recomp_prerelease(const std::string& ver) { return release(ver).value("status", "") == "prerelease"; }
std::string wanted_recomp_version() {
  const std::string& s = store().launcher.recomp_version;
  return !s.empty() && !release(s).empty() ? s : default_recomp_version();
}

fs::path bundled_recomp_dir(const std::string& ver) {
  const std::string v = ver.empty() ? wanted_recomp_version() : ver;
  return paths().data / "recomp" / release(v).value("folder", "Persona2-Recompiler-" + v);
}

std::string installed_recomp_version(const fs::path& root) {
  std::string m;
  if (read_file(root / kInstalled, m)) {
    auto sp = trim(m).find_last_of(' ');
    if (sp != std::string::npos) return trim(m).substr(sp + 1);
  }
  return {};
}

void settle_recomp_version() {
  auto& l = store().launcher;
  if (!l.recomp_version.empty()) return;
  // Launchers before 1.1.1 knew only v1.1: keep the version whose games are already compiled.
  for (const auto& v : recomp_versions()) {
    RecompInfo r = locate_recomp(l.recomp_dir, v);
    if (r.ok() && r.version == v && (r.built(GameId::IS) || r.built(GameId::EP))) {
      l.recomp_version = v;
      store().save_launcher();
      return;
    }
  }
}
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
  std::string want = wanted_recomp_version();
  fs::path own_msys = bundled_msys_dir();
  std::string stamp;
  bool own_msys_ready = read_file(own_msys / kMsysReady, stamp) && trim(stamp) == msys_packages() && msys_complete(own_msys);
  bool need_recomp = !r.ok();
  bool ours = need_recomp || fs::exists(r.root / kInstalled, ec);
  // No MSYS2 at all, or our recomp with an incomplete one. A player's own setup is left as it is.
  bool need_msys = !own_msys_ready && (r.msys.empty() || (ours && !msys_complete(r.msys)));
  // our recomp, but fixes from an older launcher
  std::string own_ver = r.ok() ? installed_recomp_version(r.root) : "";
  bool refix = !own_ver.empty() && (!read_file(r.root / kFixStamp, stamp) || trim(stamp) != fixes_stamp(own_ver));
  if (!need_recomp && !need_msys && !refix) return {};
  if (!allow_download && (need_recomp || need_msys)) return need_recomp ? "e_norecomp" : "e_nomsys";
  if (need_recomp) {
    job.setup = 1;
    job.step_progress = 0;
    std::string e = install_recomp(job, want);
    // The pinned prerelease zip was replaced upstream (hash changed): fall back to the stable release.
    std::string fb = pin().value("fallback", "");
    if (e == "e_setuphash" && store().launcher.recomp_version.empty() && !fb.empty() && fb != want) {
      job.add_log("Recomp " + want + " no longer matches its pinned SHA-256: using " + fb);
      e = install_recomp(job, fb);
      if (e.empty()) {
        store().launcher.recomp_version = fb;
        store().save_launcher();
      }
    }
    if (!e.empty()) return e;
  } else if (refix) {
    job.setup = 1;
    std::string e = apply_fixes(job, own_ver, r.root, false);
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
