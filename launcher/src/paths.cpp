#include "paths.h"

#include <SDL3/SDL.h>
#include <windows.h>

namespace p2 {

static Paths g_paths;

Paths resolve_paths(const std::string& data_override) {
  Paths p;
  wchar_t buf[MAX_PATH * 4];
  DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
  p.exe_dir = fs::path(std::wstring(buf, n)).parent_path();

  std::string rl = getenv_str("RECOMPLAUNCHER");
  std::error_code ec;
  p.recomplauncher = rl == "1" || fs::is_directory(p.exe_dir / "recompdata", ec);

  std::string rl_data = getenv_str("RECOMPLAUNCHER_DATA");
  if (!data_override.empty()) {
    p.data = u8path(data_override);
  } else if (!rl_data.empty()) {
    p.data = u8path(rl_data);  // has priority over portable mode
  } else if (fs::exists(p.exe_dir / "portable.txt", ec)) {
    p.portable = true;
    p.data = p.exe_dir / "data";
  } else if (char* pref = SDL_GetPrefPath("Persona2Launcher", "Launcher")) {
    p.data = u8path(pref);
    SDL_free(pref);
  } else {
    p.data = p.exe_dir / "data";
  }
  fs::create_directories(p.data, ec);
  return p;
}

const Paths& paths() { return g_paths; }
void set_paths(const Paths& p) { g_paths = p; }

// Embedded assets -------------------------------------------------------------
#define P2_ASSET(sym) extern "C" const char p2a_##sym[], p2a_##sym##_end[];
P2_ASSET(font_anton)
P2_ASSET(font_barlow_m)
P2_ASSET(font_barlow_sb)
P2_ASSET(font_barlow_b)
P2_ASSET(font_barlowc_sb)
P2_ASSET(font_barlowc_b)
P2_ASSET(font_dela)
P2_ASSET(font_noto)
P2_ASSET(font_symbols)
P2_ASSET(gamecontrollerdb)
P2_ASSET(i18n_fr)
P2_ASSET(i18n_en)
P2_ASSET(i18n_it)
P2_ASSET(i18n_es)
P2_ASSET(i18n_de)
P2_ASSET(i18n_ptbr)
P2_ASSET(theme_is)
P2_ASSET(theme_ep)
P2_ASSET(catalogue)
P2_ASSET(upstream)
#undef P2_ASSET

std::string_view asset(std::string_view name) {
#define A(sym) \
  if (name == #sym) return std::string_view(p2a_##sym, size_t(p2a_##sym##_end - p2a_##sym));
  A(font_anton)
  A(font_barlow_m)
  A(font_barlow_sb)
  A(font_barlow_b)
  A(font_barlowc_sb)
  A(font_barlowc_b)
  A(font_dela)
  A(font_noto)
  A(font_symbols)
  A(gamecontrollerdb)
  A(i18n_fr)
  A(i18n_en)
  A(i18n_it)
  A(i18n_es)
  A(i18n_de)
  A(i18n_ptbr)
  A(theme_is)
  A(theme_ep)
  A(catalogue)
  A(upstream)
#undef A
  return {};
}

}  // namespace p2
