// Patch catalogue (patches/catalogue.json): translations downloaded from their official releases.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace p2 {

struct Patch {
  std::string id, game, code, name, author, license, license_url, source, url, file, sha256, tool, status, note,
      requires_sha1;
  std::string base;  // ep-build: the patch whose download this one builds on (ep-fr -> ep-en)
  std::vector<std::string> editions;  // disc IDs, e.g. ULES-01557
  uint64_t size = 0;
  // xdelta: one file applied with xdelta3. ep-build: EP rebuilt by ep-fr/build_ep.py from the English patch
  // (its own download, or the one of `base`), plus the French text embedded in the launcher.
  bool downloadable() const {
    if (tool == "ep-build") return !base.empty() || (!url.empty() && !sha256.empty());
    return !url.empty() && !sha256.empty() && tool == "xdelta";
  }
  bool original() const { return tool == "none"; }
};

const std::vector<Patch>& catalogue();
std::vector<const Patch*> patches_for(GameId g);
const Patch* find_patch(const std::string& id);
// The patch whose file gets downloaded for p (its base for ep-fr), p itself otherwise.
const Patch* download_of(const Patch* p);

}  // namespace p2
