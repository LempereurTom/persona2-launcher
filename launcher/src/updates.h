// Update check: latest GitHub release of the launcher and of the recomp. Informs only, downloads nothing.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace p2 {

struct UpdateInfo {
  std::string what;     // "launcher" / "recomp"
  std::string current;  // "0.1.0", "v1.1"
  std::string latest;   // tag of the latest release
  std::string url;      // its page
};

// Release repositories (owner/name).
inline constexpr const char* kLauncherRepo = "LempereurTom/persona2-launcher";
inline constexpr const char* kRecompRepo = "Saumayd/Persona2-PSP-Recomp";

// True if tag b is a newer version than a ("v1.2" > "1.1.9"; non-numeric parts are ignored).
bool version_newer(const std::string& a, const std::string& b);

// Queries GitHub (at most once a day unless force: the answer is cached in {data}/cache/updates.json).
// Unreachable or private repositories are skipped silently.
std::vector<UpdateInfo> check_updates(bool force);

struct UpdateJob {
  std::atomic<bool> done{false};
  std::vector<UpdateInfo> found;  // read once done
};
void start_update_check(std::shared_ptr<UpdateJob> job, bool force);

}  // namespace p2
