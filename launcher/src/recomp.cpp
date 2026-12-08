#include "recomp.h"

#include <windows.h>

#include <algorithm>
#include <ctime>
#include <regex>

#include "bootstrap.h"
#include "catalogue.h"
#include "iso.h"
#include "paths.h"

namespace p2 {

static RecompInfo g_recomp;
RecompInfo& recomp() { return g_recomp; }

static bool looks_like_recomp(const fs::path& p) {
  std::error_code ec;
  return fs::is_directory(p / "source" / "profiles" / "p2_common", ec);
}

// "v1.1", "v1.2"... from the launcher's install marker, the folder name, then the README; "?" if unknown.
static std::string recomp_version_of(const fs::path& root) {
  std::string v = installed_recomp_version(root);
  if (!v.empty()) return v;
  static const std::regex re(R"(v1\.[0-9]+)");
  std::smatch m;
  std::string t = pathstr(root.filename());
  if (std::regex_search(t, m, re)) return m.str();
  for (auto f : {"README.txt", "Start here.md"})
    if (read_file(root / f, t)) {
      t = t.substr(0, 4096);
      if (std::regex_search(t, m, re)) return m.str();
    }
  return "?";
}

static bool is_msys_root(const fs::path& m) {
  std::error_code ec;
  // pacman tells MSYS2 from Git for Windows, which also has usr\bin\bash.exe and shows up in the PATH
  return !m.empty() && fs::exists(m / "usr" / "bin" / "bash.exe", ec) && fs::exists(m / "usr" / "bin" / "pacman.exe", ec);
}

// Install folders of MSYS2 from its installer's uninstall entries (custom install paths).
static std::vector<fs::path> msys_from_registry() {
  std::vector<fs::path> out;
  for (HKEY hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
    HKEY un;
    if (RegOpenKeyExW(hive, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ, &un) != ERROR_SUCCESS)
      continue;
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
      DWORD n = 256;
      if (RegEnumKeyExW(un, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
      wchar_t disp[256], loc[MAX_PATH];
      DWORD ds = sizeof disp, ls = sizeof loc;
      if (RegGetValueW(un, name, L"DisplayName", RRF_RT_REG_SZ, nullptr, disp, &ds) != ERROR_SUCCESS) continue;
      if (std::wstring(disp).rfind(L"MSYS2", 0) != 0) continue;
      if (RegGetValueW(un, name, L"InstallLocation", RRF_RT_REG_SZ, nullptr, loc, &ls) == ERROR_SUCCESS)
        out.push_back(fs::path(loc));
    }
    RegCloseKey(un);
  }
  return out;
}

// The player's MSYS2 roots, in the order they are tried: next to the recomp, env, PATH, installer, usual folders.
static std::vector<fs::path> msys_candidates(const fs::path& recomp_root) {
  std::vector<fs::path> c;
  if (!recomp_root.empty()) c.insert(c.end(), {recomp_root / "msys64", recomp_root.parent_path() / "msys64"});
  for (const char* e : {"P2_MSYS_DIR", "MSYS2_ROOT"})
    if (auto v = getenv_str(e); !v.empty()) c.push_back(u8path(v));
  // PATH entries such as C:\msys64\ucrt64\bin or C:\msys64\usr\bin
  std::string path = getenv_str("PATH");
  for (size_t a = 0; a <= path.size();) {
    size_t b = path.find(';', a);
    if (b == std::string::npos) b = path.size();
    fs::path p = u8path(path.substr(a, b - a));
    if (lower(pathstr(p.filename())) == "bin") {
      fs::path up = p.parent_path();
      std::string env = lower(pathstr(up.filename()));
      if (env == "usr" || env == "ucrt64" || env == "mingw64" || env == "clang64") c.push_back(up.parent_path());
    }
    a = b + 1;
  }
  for (auto& m : msys_from_registry()) c.push_back(m);
  c.push_back(fs::path(L"C:\\msys64"));
  c.push_back(fs::path(L"C:\\tools\\msys64"));  // Chocolatey
  if (auto h = getenv_str("USERPROFILE"); !h.empty()) c.push_back(u8path(h) / "scoop" / "apps" / "msys2" / "current");
  c.push_back(fs::path(L"D:\\msys64"));
  return c;
}

// The player's own complete MSYS2 first, then the launcher's copy in {data} when it is complete, then whatever
// MSYS2 exists (ensure_toolchain decides what to do with an incomplete one). Needs no recomp folder.
fs::path locate_msys(const fs::path& recomp_root) {
  auto ms = msys_candidates(recomp_root);
  std::error_code ec;
  fs::path own = bundled_msys_dir();
  auto is_own = [&](const fs::path& m) { return fs::exists(m, ec) && fs::exists(own, ec) && fs::equivalent(m, own, ec); };
  for (auto& m : ms)
    if (msys_complete(m) && !is_own(m)) return m;
  if (msys_complete(own)) return own;
  for (auto& m : ms)
    if (is_msys_root(m) && !is_own(m)) return m;
  return is_msys_root(own) ? own : fs::path();
}

RecompInfo locate_recomp(const std::string& configured, const std::string& want_in) {
  RecompInfo r;
  const std::string want = want_in.empty() ? wanted_recomp_version() : want_in;
  std::vector<fs::path> forced, nearby;
  if (!configured.empty()) forced.push_back(u8path(configured));
  if (auto e = getenv_str("P2_RECOMP_DIR"); !e.empty()) forced.push_back(u8path(e));
  const fs::path& x = paths().exe_dir;
  nearby.push_back(x / "recomp");
  fs::path up = x;
  for (int i = 0; i < 4; ++i) {
    nearby.push_back(up / ("Persona2-Recompiler-" + want));
    nearby.push_back(up / "Persona2-Recompiler");
    up = up.parent_path();
  }
  nearby.push_back(bundled_recomp_dir(want));  // installed by --prepare (RecompLauncher)
  for (auto& c : forced)
    if (looks_like_recomp(c)) {
      r.root = fs::weakly_canonical(c);
      break;
    }
  if (!r.ok())  // auto-detected folders only count when they hold the chosen version
    for (auto& c : nearby)
      if (looks_like_recomp(c) && recomp_version_of(c) == want) {
        r.root = fs::weakly_canonical(c);
        break;
      }
  r.msys = locate_msys(r.root);  // also without a recomp: the first setup then reuses the player's MSYS2
  if (!r.ok()) return r;
  r.version = recomp_version_of(r.root);
  return r;
}

bool RecompInfo::built(GameId g) const {
  std::error_code ec;
  return ok() && fs::exists(exe(g), ec);
}

std::vector<std::string> RecompInfo::msys_path() const {
  if (msys.empty()) return {};
  return {pathstr(msys / "ucrt64" / "bin"), pathstr(msys / "usr" / "bin")};
}

// --- variants -------------------------------------------------------------------

static const char* kMarker = ".p2launcher";

void write_variant_marker(const fs::path& dir, const std::string& patch_id, const std::string& version) {
  write_file_atomic(dir / kMarker, "patch=" + patch_id + "\n" + (version.empty() ? "" : "version=" + version + "\n"));
}

std::string variant_patch_version(const fs::path& dir) {
  std::string m;
  if (!read_file(dir / kMarker, m)) return "";
  return ini_parse(m)[""]["version"];
}

std::string guess_patch(GameId g, const fs::path& dir) {
  std::string m;
  if (read_file(dir / kMarker, m)) {
    auto ini = ini_parse(m);
    if (!ini[""]["patch"].empty()) return ini[""]["patch"];
  }
  std::vector<std::string> names = {lower(pathstr(dir.filename()))};
  // disc.iso is usually a hard link to the image it was prepared from: its other names tell the patch.
  std::wstring disc = (dir / "disc.iso").wstring();
  wchar_t name[MAX_PATH * 2];
  DWORD len = (DWORD)std::size(name);
  HANDLE h = FindFirstFileNameW(disc.c_str(), 0, &len, name);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      names.push_back(lower(narrow(name)));
      len = (DWORD)std::size(name);
    } while (FindNextFileNameW(h, &len, name));
    FindClose(h);
  }
  for (auto& p : patches_for(g)) {
    if (p->original()) continue;
    std::string code = lower(p->code);
    for (auto& n : names)
      if (n.find("_" + code) != std::string::npos || n.find(code + "_") != std::string::npos ||
          n == code || n.ends_with("/" + code) || n.ends_with("\\" + code))
        return p->id;
  }
  return std::string(gid_str(g)) + "-vo";
}

int adopt_existing_variants(GameId g) {
  GameState& s = store().st(g);
  std::vector<fs::path> roots;
  if (recomp().ok()) roots.push_back(recomp().profile_dir(g));
  roots.push_back(paths().build() / gid_str(g));
  int added = 0;
  std::error_code ec;
  // forget variants whose folder disappeared
  for (int i = (int)s.variants.size() - 1; i >= 0; --i)
    if (!fs::exists(u8path(s.variants[i].dir) / "EBOOT.ELF", ec)) {
      s.variants.erase(s.variants.begin() + i);
      if (s.active >= i) s.active--;
    }
  for (auto& root : roots) {
    if (!fs::is_directory(root, ec)) continue;
    for (auto& e : fs::directory_iterator(root, ec)) {
      if (!e.is_directory()) continue;
      std::string fname = pathstr(e.path().filename());
      bool recomp_tree = root == (recomp().ok() ? recomp().profile_dir(g) : fs::path());
      if (recomp_tree && fname.rfind("game", 0) != 0) continue;
      if (!fs::exists(e.path() / "EBOOT.ELF", ec) || !fs::exists(e.path() / "disc.iso", ec)) continue;
      std::string dir = pathstr(fs::weakly_canonical(e.path()));
      bool known = std::any_of(s.variants.begin(), s.variants.end(), [&](auto& v) { return v.dir == dir; });
      if (known) continue;
      s.variants.push_back({dir, guess_patch(g, e.path())});
      ++added;
    }
  }
  // Folders prepared outside the launcher: take the disc id from their PARAM.SFO.
  if (s.disc_id.empty())
    for (auto& v : s.variants) {
      std::string sfo;
      if (!read_file(u8path(v.dir) / "psp_game" / "param.sfo", sfo)) continue;
      auto kv = parse_sfo(sfo);
      if (!kv["DISC_ID"].empty()) {
        s.disc_id = kv["DISC_ID"];
        break;
      }
    }
  if (s.active < 0 && !s.variants.empty()) {
    // prefer a translation over the original
    s.active = 0;
    for (size_t i = 0; i < s.variants.size(); ++i)
      if (!s.variants[i].patch.ends_with("-vo")) {
        s.active = (int)i;
        break;
      }
  }
  return added;
}

GameStatus game_status(GameId g) {
  const GameState& s = store().st(g);
  std::error_code ec;
  if (recomp().built(g) && s.cur() && fs::exists(u8path(s.cur()->dir) / "EBOOT.ELF", ec)) return GameStatus::Ready;
  return GameStatus::Setup;
}

// --- p2_config.ini ----------------------------------------------------------------

static std::vector<fs::path> recomp_config_files(GameId g) {
  std::vector<fs::path> v;
  if (recomp().ok()) v.push_back(recomp().build_dir(g) / "bin" / "p2_config.ini");
  std::string appdata = getenv_str("APPDATA");
  if (!appdata.empty()) v.push_back(u8path(appdata) / "Persona2Recomp" / "Persona2" / "p2_config.ini");
  return v;
}

static std::vector<std::pair<std::string, std::string>> read_flat(const fs::path& p) {
  std::vector<std::pair<std::string, std::string>> kv;
  std::string text;
  if (!read_file(p, text)) return kv;
  for (auto& raw : split(text, '\n')) {
    std::string l = trim(raw);
    size_t eq = l.find('=');
    if (eq == std::string::npos || l[0] == ';' || l[0] == '[') continue;
    kv.emplace_back(trim(l.substr(0, eq)), trim(l.substr(eq + 1)));
  }
  return kv;
}

static fs::path newest(const std::vector<fs::path>& files) {
  fs::path best;
  fs::file_time_type bt{};
  std::error_code ec;
  for (auto& f : files) {
    auto t = fs::last_write_time(f, ec);
    if (!ec && (best.empty() || t > bt)) best = f, bt = t;
  }
  return best;
}

void apply_recomp_config(GameId g) {
  auto files = recomp_config_files(g);
  auto kv = read_flat(newest(files));
  const GameSettings& s = store().cfg(g);
  for (auto& key : kRecompKeys) {
    std::string val = std::to_string(s.get(key));
    auto it = std::find_if(kv.begin(), kv.end(), [&](auto& p) { return p.first == key; });
    if (it != kv.end()) it->second = val;
    else kv.emplace_back(key, val);
  }
  std::string out;
  for (auto& [k, v] : kv) out += k + "=" + v + "\n";
  for (auto& f : files) write_file_atomic(f, out);
}

void read_back_recomp_config(GameId g) {
  auto kv = read_flat(newest(recomp_config_files(g)));
  GameSettings& s = store().cfg(g);
  for (auto& [k, v] : kv)
    if (std::find(kRecompKeys.begin(), kRecompKeys.end(), k) != kRecompKeys.end()) {
      try {
        s.set(k, std::stoi(v));
      } catch (...) {
      }
    }
  store().save_games();
}

std::vector<std::string> game_command(GameId g, const fs::path& game_dir) {
  return {pathstr(recomp().exe(g)), pathstr(game_dir)};
}

ProcOptions game_env(GameId g) {
  ProcOptions o;
  o.cwd = recomp().exe(g).parent_path();
  // The exe needs the MSYS2 runtime DLLs (copied next to it by the build); keep MSYS2 first in PATH as a fallback.
  o.path_prepend = recomp().msys_path();
  if (store().cfg(g).get("l_loglevel") == 1) o.env["P2_STUB_TRACE"] = "1";
  return o;
}

// --- saves ------------------------------------------------------------------------

fs::path saves_dir(const fs::path& game_dir) { return game_dir / "ms0" / "PSP" / "SAVEDATA"; }

std::vector<SaveSlot> list_saves(const fs::path& game_dir) {
  std::vector<SaveSlot> v;
  std::error_code ec;
  for (auto& e : fs::directory_iterator(saves_dir(game_dir), ec)) {
    if (!e.is_directory()) continue;
    std::string n = pathstr(e.path().filename());
    if (n.ends_with("INST")) continue;  // UMD install data, not a save
    SaveSlot s;
    s.name = n;
    auto t = fs::last_write_time(e.path(), ec);
    auto sys = std::chrono::system_clock::now() + (t - fs::file_time_type::clock::now());
    s.mtime = std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
    v.push_back(s);
  }
  std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.name < b.name; });
  return v;
}

int import_psp_saves(GameId g, const fs::path& from_in, const fs::path& game_dir, int* skipped) {
  static const std::vector<std::string> kIs = {"ULUS10584", "ULES01557", "NPJH50329", "ULJM05759"};
  static const std::vector<std::string> kEp = {"NPJH50581", "ULJM06081"};
  const auto& prefixes = g == GameId::IS ? kIs : kEp;
  std::error_code ec;
  fs::path from = from_in;
  if (fs::is_directory(from / "PSP" / "SAVEDATA", ec)) from = from / "PSP" / "SAVEDATA";
  else if (fs::is_directory(from / "SAVEDATA", ec)) from = from / "SAVEDATA";
  std::vector<fs::path> candidates;
  auto is_slot = [&](const fs::path& p) {
    std::string n = pathstr(p.filename());
    return std::any_of(prefixes.begin(), prefixes.end(), [&](auto& pre) { return n.rfind(pre, 0) == 0; }) &&
           fs::exists(p / "PARAM.SFO", ec);
  };
  if (is_slot(from)) candidates.push_back(from);
  else
    for (auto& e : fs::directory_iterator(from, ec))
      if (e.is_directory() && is_slot(e.path())) candidates.push_back(e.path());
  fs::path dst = saves_dir(game_dir);
  fs::create_directories(dst, ec);
  int copied = 0, skip = 0;
  for (auto& c : candidates) {
    fs::path target = dst / c.filename();
    if (fs::exists(target, ec)) {  // never replace an existing slot
      ++skip;
      continue;
    }
    fs::path tmp = dst / (".import-" + pathstr(c.filename()));
    fs::remove_all(tmp, ec);
    fs::copy(c, tmp, fs::copy_options::recursive, ec);
    if (!ec) fs::rename(tmp, target, ec);
    if (ec) {
      fs::remove_all(tmp, ec);
      ++skip;
    } else {
      ++copied;
    }
  }
  if (skipped) *skipped = skip;
  return copied;
}

bool backup_saves(GameId g, const fs::path& game_dir, std::string* out_dir) {
  std::time_t t = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M%S", std::localtime(&t));
  fs::path dst = paths().backups() / gid_str(g) / stamp;
  std::error_code ec;
  fs::create_directories(dst, ec);
  fs::copy(saves_dir(game_dir), dst, fs::copy_options::recursive, ec);
  if (out_dir) *out_dir = pathstr(dst);
  return !ec;
}

}  // namespace p2
