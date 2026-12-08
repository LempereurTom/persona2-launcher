// Preparation pipeline: verify the image, apply a patch, extract the EBOOT, recompile, compile, smoke test.
// Runs on a worker thread; the UI and --prepare read its progress.
#pragma once
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include "catalogue.h"
#include "iso.h"

namespace p2 {

struct PrepareRequest {
  GameId game = GameId::IS;
  fs::path image;             // user's ISO / CSO (never modified)
  std::string patch_id;       // catalogue id; "<g>-vo" for the original
  bool force_rebuild = false; // recompile even if the exe exists
  bool allow_download = false;
  bool skip_hash = false;
  std::string known_sha1;     // SHA-1 of the image already computed by the caller: still checked against the patch
  bool stage_only = false;    // stop after step 2 (game folder ready, nothing compiled, run or registered)
  fs::path existing_dir;      // rebuild only: an already prepared game folder (steps 0-2 skipped)
};

struct PrepareJob {
  // 6 steps: 0 verify, 1 patch, 2 EBOOT, 3 recompile (analyze + generate), 4 compile, 5 link + smoke
  static constexpr int kSteps = 6;
  static constexpr double kWeights[kSteps] = {8, 10, 6, 52, 20, 4};

  std::atomic<int> step{0};
  std::atomic<int> setup{0};  // before step 0: 1 downloading the recomp, 2 installing MSYS2 (bootstrap.h)
  std::atomic<double> step_progress{0};
  std::atomic<bool> done{false};
  std::atomic<bool> ok{false};
  bool cancel = false;  // set by the UI thread, read by run_process
  std::atomic<long long> funcs_done{0}, funcs_total{0};
  std::atomic<long long> started_ms{0};

  std::mutex mu;
  std::deque<std::string> log;   // last lines
  std::string error;             // i18n key or text
  std::string result_dir;
  int exit_code = 0;             // 10 wrong game, 11 wrong edition, 14 recomp / MSYS2 setup

  double progress() const;
  void add_log(const std::string& line);
  std::string last_log(int n);
};

// Starts the job on a thread (detached; the job object must outlive it: keep it in a shared_ptr).
void start_prepare(std::shared_ptr<PrepareJob> job, PrepareRequest req);
// Synchronous version used by --prepare (prints "progress x text" lines).
bool run_prepare(PrepareJob& job, const PrepareRequest& req);

// Milliseconds on the monotonic clock PrepareJob::started_ms is measured with.
long long now_ms();

// Optimisation level of the recompiled code (setting l_optlevel: 0 -Og, 1 -O1, 2 -O2).
std::string opt_flag(int level);                 // "g", "1", "2": PSPRECOMP_GENERATED_OPT_LEVEL
std::string built_opt_flag(GameId g);            // level of the exe in place ("" none, "?" unknown)
int compile_estimate_s(GameId g, int level);     // last measured compile time, else a default

// Version of what a patch installs: its download's SHA-256, plus the embedded French layer for
// ep-fr. "" for the untouched games. A variant built from another version is outdated.
std::string patch_version(const Patch& p);
bool variant_outdated(GameId g);  // the active variant was built from an older patch
// False when the game's exe was compiled from another EBOOT than this folder's (one exe per game: after
// switching variant it must be recompiled). True when it matches or cannot be told.
bool exe_matches_variant(GameId g, const fs::path& variant_dir);

// Variant folder for a game + patch: {data}/build/<g>/<code>.
fs::path variant_dir(GameId g, const std::string& patch_id);

// Downloads with the system curl.exe (Windows 10+). progress(0..1).
bool download_file(const std::string& url, const fs::path& out, const bool* cancel,
                   const std::function<void(double)>& progress, std::string* err);

}  // namespace p2
