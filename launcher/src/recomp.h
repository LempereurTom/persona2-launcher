// Driving the upstream recomp v1.1 (Saumayd/Persona2-PSP-Recomp), see ARCHITECTURE-RECOMP.md.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace p2 {

struct RecompInfo {
  fs::path root;      // folder holding source/ (Persona2-Recompiler-v1.1)
  fs::path msys;      // msys64 root
  std::string version;
  bool ok() const { return !root.empty(); }
  fs::path source() const { return root / "source"; }
  fs::path build_dir(GameId g) const { return source() / "out" / (std::string(gid_profile(g)) + "-win"); }
  fs::path exe(GameId g) const { return build_dir(g) / "bin" / (std::string(gid_profile(g)) + ".exe"); }
  fs::path profile_dir(GameId g) const { return source() / "profiles" / gid_profile(g); }
  bool built(GameId g) const;
  std::vector<std::string> msys_path() const;  // ucrt64/bin, usr/bin
};

// configured (settings) or P2_RECOMP_DIR win; otherwise a folder near the exe holding the wanted version
// (want, default: wanted_recomp_version()), then the one the launcher installs in {data}/recomp.
RecompInfo locate_recomp(const std::string& configured, const std::string& want = "");
RecompInfo& recomp();

// MSYS2 root: next to the recomp, the player's (env, PATH, installer, usual folders), then the launcher's own.
fs::path locate_msys(const fs::path& recomp_root);

// Finds game folders already prepared next to the recomp (profiles/<p>/game*) and in {data}/build/<g>/*,
// and registers them as variants of the game. Returns the number added.
int adopt_existing_variants(GameId g);
// Guesses which catalogue patch a prepared folder holds (marker file, folder suffix, hard-link names).
std::string guess_patch(GameId g, const fs::path& dir);
// .p2launcher: patch id, and the version of the patch the folder was built from (see patch_version).
void write_variant_marker(const fs::path& dir, const std::string& patch_id, const std::string& version = "");
std::string variant_patch_version(const fs::path& dir);  // "" for folders built before it was recorded

enum class GameStatus { Ready, Setup };
GameStatus game_status(GameId g);

// Copies one game's settings into the recomp's p2_config.ini (both locations it reads),
// keeping keys the launcher does not manage.
void apply_recomp_config(GameId g);
// After the game exits: reads back what the player changed in the in-game F1 menu.
void read_back_recomp_config(GameId g);

std::vector<std::string> game_command(GameId g, const fs::path& game_dir);
ProcOptions game_env(GameId g);

// Save slots in <game>/ms0/PSP/SAVEDATA.
struct SaveSlot {
  std::string name;
  int64_t mtime = 0;
};
std::vector<SaveSlot> list_saves(const fs::path& game_dir);
fs::path saves_dir(const fs::path& game_dir);
int import_psp_saves(GameId g, const fs::path& from, const fs::path& game_dir, int* skipped);
bool backup_saves(GameId g, const fs::path& game_dir, std::string* out_dir);

}  // namespace p2
