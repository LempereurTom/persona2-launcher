#include "epfr.h"

#include <cstring>

#include "paths.h"
#include "recomp.h"
#include "sha.h"

namespace p2 {

std::string epfr_stamp() {
  static const std::string stamp = [] {
    Sha1 h;
    for (auto& f : epfr_files()) {
      h.update(f.path, std::strlen(f.path) + 1);
      h.update(f.begin, size_t(f.end - f.begin));
    }
    return h.hex();
  }();
  return stamp;
}

fs::path extract_epfr(std::string* err) {
  fs::path dir = paths().data / "tools" / "ep-fr";
  std::string stamp = epfr_stamp();
  std::string have;
  std::error_code ec;
  if (read_file(dir / ".stamp", have) && trim(have) == stamp) return dir;
  fs::remove_all(dir, ec);
  for (auto& f : epfr_files()) {
    fs::path p = dir / u8path(f.path);
    fs::create_directories(p.parent_path(), ec);
    if (!write_file_atomic(p, std::string(f.begin, size_t(f.end - f.begin)))) {
      if (err) *err = "cannot write " + pathstr(p);
      return {};
    }
  }
  write_file_atomic(dir / ".stamp", stamp + "\n");
  return dir;
}

fs::path epfr_text_dir(const fs::path& extracted) {
  std::error_code ec;
  fs::path dev = paths().exe_dir / "ep-fr" / "text";
  if (fs::is_directory(dev, ec)) return dev;
  return extracted / "text";
}

fs::path find_python() {
  std::error_code ec;
  std::vector<fs::path> c;
  const RecompInfo& r = recomp();
  if (!r.msys.empty()) c.push_back(r.msys / "ucrt64" / "bin" / "python.exe");
  c.push_back(L"C:\\msys64\\ucrt64\\bin\\python.exe");
  for (auto& p : c)
    if (fs::exists(p, ec)) return p;
  return {};
}

}  // namespace p2
