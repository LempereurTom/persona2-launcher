// Where the launcher reads and writes. RecompLauncher rules: only {install} and {data}.
#pragma once
#include "util.h"

namespace p2 {

struct Paths {
  fs::path exe_dir;     // folder of P2Launcher.exe
  fs::path data;        // config, saves, builds, cache, logs
  bool recomplauncher = false;  // RECOMPLAUNCHER=1 or recompdata/ next to the exe
  bool portable = false;

  fs::path launcher_ini() const { return data / "launcher.ini"; }
  fs::path games_json() const { return data / "games.json"; }
  fs::path config_ini() const { return data / "p2_config.ini"; }  // [is] / [ep] sections
  fs::path logs() const { return data / "logs"; }
  fs::path cache() const { return data / "cache"; }
  fs::path build() const { return data / "build"; }
  fs::path backups() const { return data / "backups"; }
};

// data_override: value of --data=, may be empty.
Paths resolve_paths(const std::string& data_override);
const Paths& paths();
void set_paths(const Paths& p);

}  // namespace p2
