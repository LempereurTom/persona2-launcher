#include "updates.h"

#include <nlohmann/json.hpp>
#include <thread>

#include "paths.h"
#include "recomp.h"
#include "util.h"

namespace p2 {

static std::vector<int> version_parts(const std::string& s) {
  std::vector<int> v;
  int cur = -1;
  for (char c : s) {
    if (c >= '0' && c <= '9') {
      cur = (cur < 0 ? 0 : cur) * 10 + (c - '0');
    } else if (cur >= 0) {
      v.push_back(cur);
      cur = -1;
      if (c != '.') break;  // "1.2-beta": stop at the suffix
    }
  }
  if (cur >= 0) v.push_back(cur);
  return v;
}

bool version_newer(const std::string& a, const std::string& b) {
  auto x = version_parts(a), y = version_parts(b);
  if (x.empty() || y.empty()) return false;
  x.resize(std::max(x.size(), y.size()), 0);
  y.resize(x.size(), 0);
  return y > x;
}

// {"tag": ..., "url": ...} of the latest release, or empty.
static nlohmann::json latest_release(const std::string& repo) {
  std::string out;
  ProcOptions o;
  auto r = run_process({"curl.exe", "-s", "-L", "--fail", "--max-time", "10", "-H", "Accept: application/vnd.github+json",
                        "-H", "User-Agent: P2Launcher", "https://api.github.com/repos/" + repo + "/releases/latest"},
                       o, [&](const std::string& l) { out += l + "\n"; });
  if (!r.started || r.exit_code != 0) return {};
  auto j = nlohmann::json::parse(out, nullptr, false);
  if (!j.is_object() || !j.contains("tag_name") || !j["tag_name"].is_string()) return {};
  return {{"tag", j["tag_name"].get<std::string>()}, {"url", j.value("html_url", "")}};
}

std::vector<UpdateInfo> check_updates(bool force) {
  fs::path cache = paths().cache() / "updates.json";
  nlohmann::json c;
  std::string text;
  if (read_file(cache, text)) c = nlohmann::json::parse(text, nullptr, false);
  if (!c.is_object()) c = nlohmann::json::object();
  bool fresh = !force && c.value("checked", (int64_t)0) > now_unix() - 24 * 3600;
  if (!fresh) {
    nlohmann::json n = nlohmann::json::object();
    n["launcher"] = latest_release(kLauncherRepo);
    n["recomp"] = latest_release(kRecompRepo);
    // Offline (both requests failed): do not remember it as a check, try again next start.
    if (n["launcher"].is_object() || n["recomp"].is_object()) {
      n["checked"] = now_unix();
      c = n;
      write_file_atomic(cache, c.dump(1));
    }
  }
  std::vector<UpdateInfo> found;
  auto consider = [&](const char* what, const std::string& current) {
    if (!c.contains(what) || !c[what].is_object()) return;
    std::string tag = c[what].value("tag", "");
    if (!tag.empty() && version_newer(current, tag)) found.push_back({what, current, tag, c[what].value("url", "")});
  };
  consider("launcher", P2L_VERSION);
  if (recomp().ok() && recomp().version != "?") consider("recomp", recomp().version);
  return found;
}

void start_update_check(std::shared_ptr<UpdateJob> job, bool force) {
  std::thread([job, force] {
    job->found = check_updates(force);
    job->done = true;
  }).detach();
}

}  // namespace p2
