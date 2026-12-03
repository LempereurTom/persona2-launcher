// Patch catalogue (patches/catalogue.json): translations downloaded from their official releases.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace p2 {

struct Patch {
  std::string id, game, code, name, author, license, license_url, source, url, file, sha256, tool, status, note,
      requires_sha1;
  std::vector<std::string> editions;  // disc IDs, e.g. ULES-01557
  uint64_t size = 0;
  bool downloadable() const { return !url.empty() && !sha256.empty() && (tool == "xdelta"); }
  bool original() const { return tool == "none"; }
};

const std::vector<Patch>& catalogue();
std::vector<const Patch*> patches_for(GameId g);
const Patch* find_patch(const std::string& id);

}  // namespace p2
