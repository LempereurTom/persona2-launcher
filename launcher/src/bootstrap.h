// First run without a recomp or MSYS2 (RecompLauncher install): downloads the pinned recomp release
// (upstream/upstream.json, SHA-256 checked), overlays the launcher's fixes (upstream/fixes), and installs
// MSYS2 with the build packages, all inside {data}. Resumable: every step can be run again.
// Never touches a recomp or an MSYS2 the player installed.
#pragma once
#include <string>
#include <vector>

#include "prepare.h"

namespace p2 {

// Pinned recomp releases (upstream/upstream.json): "v1.2" (prerelease, default), "v1.1" (stable).
std::vector<std::string> recomp_versions();  // newest first
std::string default_recomp_version();
bool recomp_prerelease(const std::string& ver);
// The player's choice (launcher.ini recomp_version), else the default.
std::string wanted_recomp_version();
// Older launchers: pins the version whose games are already compiled, so updating rebuilds nothing.
void settle_recomp_version();
fs::path bundled_recomp_dir(const std::string& ver = "");  // {data}/recomp/Persona2-Recompiler-<ver>
std::string installed_recomp_version(const fs::path& root);  // "" unless the launcher installed it
fs::path bundled_msys_dir();    // {data}/msys64
// MSYS2 has everything the recomp build and the EP tools need.
bool msys_complete(const fs::path& msys);

// Makes recomp() usable (installs what is missing). Sets job.setup (1 recomp, 2 MSYS2) while it works.
// Returns "" or an i18n error key (exit code 14).
std::string ensure_toolchain(PrepareJob& job, bool allow_download);

}  // namespace p2
