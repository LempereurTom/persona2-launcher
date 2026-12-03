// Small helpers: UTF-8 paths, files, processes, time.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace p2 {

std::wstring widen(std::string_view s);
std::string narrow(std::wstring_view s);
fs::path u8path(std::string_view s);
std::string pathstr(const fs::path& p);  // UTF-8

bool read_file(const fs::path& p, std::string& out);
bool write_file_atomic(const fs::path& p, std::string_view data);
std::string trim(std::string_view s);
std::string lower(std::string_view s);
std::vector<std::string> split(std::string_view s, char sep);
std::string replace_all(std::string s, std::string_view from, std::string_view to);
int64_t now_unix();
std::string human_size(uint64_t bytes, bool decimal_comma);
std::string human_duration(int64_t seconds);  // "18:32" (h:mm)

std::string getenv_str(const char* name);

// Embedded assets (see CMake: .incbin).
std::string_view asset(std::string_view name);

// Process execution -------------------------------------------------------
struct ProcResult {
  int exit_code = -1;
  bool started = false;
};
using LineFn = std::function<void(const std::string&)>;
struct ProcOptions {
  fs::path cwd;
  std::map<std::string, std::string> env;  // added / overridden variables
  std::vector<std::string> path_prepend;    // prepended to PATH
  bool hidden = true;                       // no console window
  const bool* cancel = nullptr;             // polled; kills the process when true
};
// Runs a command (argv[0] = program), streams merged stdout/stderr lines to on_line.
ProcResult run_process(const std::vector<std::string>& argv, const ProcOptions& opt, const LineFn& on_line);
// Starts a detached process with stdout/stderr redirected to log_file. Returns pid or 0.
struct Spawned {
  void* handle = nullptr;
  uint32_t pid = 0;
};
Spawned spawn_logged(const std::vector<std::string>& argv, const ProcOptions& opt, const fs::path& log_file);
bool process_running(Spawned& s, int* exit_code);
// True if a process whose image has this file name (case-insensitive) is running.
bool exe_running(const fs::path& exe);
void close_spawned(Spawned& s);

void open_in_explorer(const fs::path& p);
void open_url(const std::string& url);  // https only
bool same_volume(const fs::path& a, const fs::path& b);
bool hardlink_or_copy(const fs::path& from, const fs::path& to, std::string* err);

}  // namespace p2
