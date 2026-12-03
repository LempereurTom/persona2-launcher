// PSP disc images: ISO and CSO (CHD: detected, not decoded yet), ISO9660 walk, PARAM.SFO.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "settings.h"

namespace p2 {

class Disc {
 public:
  virtual ~Disc() = default;
  virtual bool read(uint64_t offset, void* dst, size_t size) = 0;
  virtual uint64_t size() const = 0;
  bool read_sectors(uint32_t lba, uint32_t count, std::string& out);
  // Finds a file by absolute path (case-insensitive), e.g. "/PSP_GAME/PARAM.SFO".
  bool find(const std::string& path, uint32_t& lba, uint32_t& size);
  bool read_file(const std::string& path, std::string& out);
};

std::unique_ptr<Disc> open_disc(const fs::path& p, std::string* err);

std::map<std::string, std::string> parse_sfo(const std::string& data);

struct DiscInfo {
  bool ok = false;
  std::string error;      // i18n key or plain text
  std::string format;     // ISO / CSO / CHD
  std::string disc_id;    // ULES-01557
  std::string title;
  int game = -1;          // 0 IS, 1 EP, -1 unknown
  std::string region;     // i18n key: r_eu, r_us, r_jp
  bool eboot_encrypted = false;
  uint64_t size = 0;
};
DiscInfo inspect_disc(const fs::path& p);

// Writes a plain ISO (for CSO input); progress may return false to cancel.
bool convert_to_iso(Disc& d, const fs::path& out, const std::function<bool(double)>& progress, std::string* err);

}  // namespace p2
