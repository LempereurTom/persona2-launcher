// Launcher settings (global) and per-game settings (independent for IS and EP).
#pragma once
#include <map>
#include <string>
#include <vector>

#include "util.h"

namespace p2 {

enum class GameId { IS = 0, EP = 1 };
inline const char* gid_str(GameId g) { return g == GameId::IS ? "is" : "ep"; }
inline const char* gid_profile(GameId g) { return g == GameId::IS ? "p2is" : "p2ep"; }
inline GameId other(GameId g) { return g == GameId::IS ? GameId::EP : GameId::IS; }

using Ini = std::map<std::string, std::map<std::string, std::string>>;  // section -> key -> value
Ini ini_parse(const std::string& text);
std::string ini_dump(const Ini& ini);

struct LauncherSettings {
  std::string lang;      // empty = system
  int glyphs = 0;        // 0 auto, 1 Xbox, 2 PlayStation, 3 Nintendo
  int motion = 0;        // 0 system, 1 reduced, 2 full
  bool sounds = true;
  int ui_volume = 6;     // 0..10
  bool check_updates = true;
  int win_w = 0, win_h = 0;
  bool fullscreen = false;
  std::string recomp_dir;  // empty = auto-detect
  std::string recomp_version;  // "v1.2", "v1.1"; empty = upstream.json default (bootstrap.h)
  std::string last_game = "is";
};

// Recomp keys of p2_config.ini (see ARCHITECTURE-RECOMP.md §4) + a few launcher-only keys.
struct GameSettings {
  std::map<std::string, int> v;
  int get(const std::string& k) const;
  void set(const std::string& k, int value) { v[k] = value; }
};
GameSettings default_game_settings(GameId g);
extern const std::vector<std::string> kRecompKeys;  // keys written to the recomp's p2_config.ini

struct Variant {
  std::string dir;    // game folder (EBOOT.ELF, disc.iso, ms0/)
  std::string patch;  // catalogue id, e.g. is-fr
};

struct GameState {
  std::string iso;        // user's original image (never modified)
  std::string disc_id;
  std::string iso_sha1;
  uint64_t iso_size = 0;
  std::vector<Variant> variants;
  int active = -1;        // index in variants
  int64_t last_session = 0;
  int64_t playtime = 0;   // seconds
  const Variant* cur() const { return active >= 0 && active < (int)variants.size() ? &variants[active] : nullptr; }
};

struct Store {
  LauncherSettings launcher;
  GameSettings game[2];
  GameState state[2];

  void load();
  void save_launcher() const;
  void save_games() const;   // p2_config.ini sections + games.json
  GameSettings& cfg(GameId g) { return game[(int)g]; }
  GameState& st(GameId g) { return state[(int)g]; }
};

Store& store();

}  // namespace p2
