#include "verify.h"

#include <algorithm>
#include <cstring>
#include <thread>
#include <nlohmann/json.hpp>

#include "iso.h"
#include "recomp.h"
#include "sha.h"

namespace p2 {

static const char* kManifest = ".p2manifest";

std::string elf_code_hash(const fs::path& elf) {
  std::string d;
  if (!read_file(elf, d) || d.size() < 0x34 || memcmp(d.data(), "\x7f" "ELF", 4) != 0) return {};
  auto u32 = [&](size_t o) { uint32_t v; memcpy(&v, d.data() + o, 4); return v; };
  auto u16 = [&](size_t o) { uint16_t v; memcpy(&v, d.data() + o, 2); return v; };
  uint32_t shoff = u32(0x20);
  uint16_t shentsize = u16(0x2E), shnum = u16(0x30);
  Sha256 h;
  for (uint16_t i = 0; i < shnum; ++i) {
    size_t sh = shoff + (size_t)i * shentsize;
    if (sh + 0x28 > d.size()) break;
    uint32_t flags = u32(sh + 8), off = u32(sh + 0x10), size = u32(sh + 0x14), type = u32(sh + 4);
    if ((flags & 4) && type == 1 && (size_t)off + size <= d.size()) h.update(d.data() + off, size);
  }
  return h.hex();
}

// Files covered by the manifest, relative with '/' separators.
static std::vector<std::string> listed_files(const fs::path& dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    fs::path rel = it->path().lexically_relative(dir);
    std::string r = pathstr(rel);
    std::replace(r.begin(), r.end(), '\\', '/');
    if (it->is_directory(ec)) {
      if (lower(r) == "ms0") it.disable_recursion_pending();
      continue;
    }
    if (r == kManifest || r == ".p2launcher") continue;  // the marker is rewritten when a folder is adopted
    out.push_back(r);
  }
  std::sort(out.begin(), out.end());
  return out;
}

static uint64_t total_size(const fs::path& dir, const std::vector<std::string>& files) {
  uint64_t t = 0;
  std::error_code ec;
  for (auto& f : files) {
    auto s = fs::file_size(dir / u8path(f), ec);
    if (!ec) t += s;
  }
  return t;
}

bool write_manifest(const fs::path& dir, const std::function<bool(double)>& progress) {
  auto files = listed_files(dir);
  uint64_t total = std::max<uint64_t>(1, total_size(dir, files)), done = 0;
  nlohmann::json j;
  j["version"] = 1;
  j["files"] = nlohmann::json::object();
  std::error_code ec;
  for (auto& f : files) {
    fs::path p = dir / u8path(f);
    uint64_t size = fs::file_size(p, ec);
    std::string sha1;
    if (!hash_file(p, &sha1, nullptr, [&](double v) { return !progress || progress((done + v * size) / (double)total); }))
      return false;
    done += size;
    j["files"][f] = {{"size", size}, {"sha1", sha1}};
  }
  return write_file_atomic(dir / kManifest, j.dump(1));
}

VerifyResult verify_variant(GameId g, const fs::path& dir, const std::function<bool(double)>& progress) {
  VerifyResult r;
  std::error_code ec;
  auto problem = [&](const char* key, const std::string& detail = {}) { r.problems.push_back({key, detail}); };
  if (dir.empty() || !fs::is_directory(dir, ec)) {
    problem("vf_nodir", pathstr(dir));
    r.done = true;
    return r;
  }
  std::string text;
  nlohmann::json man;
  if (read_file(dir / kManifest, text)) man = nlohmann::json::parse(text, nullptr, false);
  if (man.is_object() && man.contains("files") && man["files"].is_object()) {
    uint64_t total = 1, done = 0;
    for (auto& [f, e] : man["files"].items()) total += e.value("size", (uint64_t)0);
    for (auto& [f, e] : man["files"].items()) {
      fs::path p = dir / u8path(f);
      uint64_t want = e.value("size", (uint64_t)0);
      ++r.files;
      if (!fs::exists(p, ec)) {
        problem("vf_missing", f);
      } else if (fs::file_size(p, ec) != want) {
        problem("vf_changed", f);
      } else {
        std::string sha1;
        if (!hash_file(p, &sha1, nullptr, [&](double v) { return !progress || progress((done + v * want) / (double)total); }))
          return r;  // cancelled: done stays false
        if (sha1 != e.value("sha1", "")) problem("vf_changed", f);
      }
      done += want;
    }
  } else {
    // folder prepared before manifests existed (or adopted): check its structure, then record it
    DiscInfo info = inspect_disc(dir / "disc.iso");
    r.files = 2;
    if (!info.ok) problem("vf_missing", "disc.iso");
    else if (info.game != (int)g) problem("vf_wronggame", info.disc_id);
    if (elf_code_hash(dir / "EBOOT.ELF").empty()) problem(fs::exists(dir / "EBOOT.ELF", ec) ? "vf_changed" : "vf_missing", "EBOOT.ELF");
    if (r.problems.empty()) {
      if (!write_manifest(dir, progress)) return r;
      r.files = (int)listed_files(dir).size();
      r.adopted = true;
    }
  }
  // the exe, and the code it was compiled from
  const RecompInfo& rc = recomp();
  if (!rc.ok() || !rc.built(g)) {
    problem("vf_noexe", rc.ok() ? pathstr(rc.exe(g).filename()) : "");
  } else {
    std::string built;
    read_file(rc.build_dir(g) / "bin" / ".p2launcher-code", built);
    built = trim(built.substr(0, built.find(' ')));  // "<code hash> O<level>"
    std::string code = elf_code_hash(dir / "EBOOT.ELF");
    if (!built.empty() && !code.empty() && built != code) {
      r.code_mismatch = true;
      problem("vf_code");
    }
  }
  r.done = true;
  return r;
}

void start_verify(std::shared_ptr<VerifyJob> job, fs::path dir) {
  std::thread([job, dir] {
    job->result = verify_variant(job->game, dir, [&](double p) {
      job->progress = p;
      return !job->cancel;
    });
    job->done = true;
  }).detach();
}

}  // namespace p2
