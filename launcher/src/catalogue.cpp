#include "catalogue.h"

#include <nlohmann/json.hpp>

#include "paths.h"

namespace p2 {

static std::vector<Patch> g_cat;
static bool g_loaded = false;

const std::vector<Patch>& catalogue() {
  if (g_loaded) return g_cat;
  g_loaded = true;
  std::string text(asset("catalogue"));
  std::string ext;  // patches/catalogue.json next to the exe wins (lets the catalogue grow without a rebuild)
  if (read_file(paths().exe_dir / "patches" / "catalogue.json", ext)) text = ext;
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (!j.is_object() || !j.contains("patches")) return g_cat;
  for (auto& o : j["patches"]) {
    Patch p;
    p.id = o.value("id", "");
    p.game = o.value("game", "");
    p.code = o.value("code", "");
    p.name = o.value("name", "");
    p.author = o.value("author", "");
    p.license = o.value("license", "");
    p.license_url = o.value("license_url", "");
    p.source = o.value("source", "");
    p.url = o.value("url", "");
    p.file = o.value("file", "");
    p.sha256 = o.value("sha256", "");
    p.tool = o.value("tool", "none");
    p.status = o.value("status", "");
    p.note = o.value("note", "");
    p.requires_sha1 = o.value("requires_sha1", "");
    p.base = o.value("base", "");
    p.size = o.value("size", (uint64_t)0);
    if (o.contains("requires"))
      for (auto& r : o["requires"]) p.editions.push_back(r.get<std::string>());
    if (!p.id.empty()) g_cat.push_back(std::move(p));
  }
  return g_cat;
}

std::vector<const Patch*> patches_for(GameId g) {
  std::vector<const Patch*> v;
  for (auto& p : catalogue())
    if (p.game == gid_str(g)) v.push_back(&p);
  return v;
}

const Patch* find_patch(const std::string& id) {
  for (auto& p : catalogue())
    if (p.id == id) return &p;
  return nullptr;
}

const Patch* download_of(const Patch* p) {
  if (p && !p->base.empty())
    if (const Patch* b = find_patch(p->base)) return b;
  return p;
}

}  // namespace p2
