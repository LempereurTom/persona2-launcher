// First run without a recomp or MSYS2 (RecompLauncher install): downloads the pinned recomp release
// (upstream/upstream.json, SHA-256 checked), overlays the launcher's fixes (upstream/fixes), and installs
// MSYS2 with the build packages, all inside {data}. Resumable: every step can be run again.
// Never touches a recomp or an MSYS2 the player installed.
#pragma once
#include <string>

#include "prepare.h"

namespace p2 {

fs::path bundled_recomp_dir();  // {data}/recomp/Persona2-Recompiler-v1.1
fs::path bundled_msys_dir();    // {data}/msys64
// MSYS2 has everything the recomp build and the EP tools need.
bool msys_complete(const fs::path& msys);

// Makes recomp() usable (installs what is missing). Sets job.setup (1 recomp, 2 MSYS2) while it works.
// Returns "" or an i18n error key (exit code 14).
std::string ensure_toolchain(PrepareJob& job, bool allow_download);

}  // namespace p2
