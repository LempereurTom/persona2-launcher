// Windowless modes for RecompLauncher: --prepare, --play=is|ep, plus --version and --check.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace p2 {

struct Args {
  std::map<std::string, std::string> kv;  // --key=value (or --key value for known keys)
  bool has(const std::string& k) const { return kv.count(k) > 0; }
  std::string get(const std::string& k) const {
    auto it = kv.find(k);
    return it == kv.end() ? std::string() : it->second;
  }
};
Args parse_args(int argc, wchar_t** argv);

void cli_out(const std::string& line);  // stdout (pipe or parent console), UTF-8, newline added
int cli_prepare(const Args& a);
int cli_play(const Args& a);
int cli_check(const Args& a);
int cli_verify(const Args& a);  // --verify=is|ep: active game folder; exit 0 ok, 1 problems

// Shared by the UI: launches a game, waits, records the session. Returns the exit code.
struct Session {
  int exit_code = -1;
  int64_t seconds = 0;
  std::string log;
};

}  // namespace p2
