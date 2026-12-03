#include "iso.h"

#include <libchdr/chd.h>
#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace p2 {

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

class IsoDisc : public Disc {
 public:
  explicit IsoDisc(const fs::path& p) : f_(p, std::ios::binary) {
    std::error_code ec;
    size_ = fs::file_size(p, ec);
  }
  bool good() const { return (bool)f_; }
  bool read(uint64_t off, void* dst, size_t n) override {
    f_.clear();
    f_.seekg((std::streamoff)off);
    f_.read((char*)dst, (std::streamsize)n);
    return (size_t)f_.gcount() == n;
  }
  uint64_t size() const override { return size_; }

 private:
  std::ifstream f_;
  uint64_t size_ = 0;
};

class CsoDisc : public Disc {
 public:
  explicit CsoDisc(const fs::path& p) : f_(p, std::ios::binary) {}
  bool open(std::string* err) {
    uint8_t h[24];
    f_.read((char*)h, 24);
    if (f_.gcount() != 24 || memcmp(h, "CISO", 4) != 0) return fail(err, "not a CSO file");
    total_ = (uint64_t)le32(h + 8) | (uint64_t)le32(h + 12) << 32;
    block_ = le32(h + 16);
    align_ = h[21];
    if (block_ == 0 || block_ > (1u << 20)) return fail(err, "bad CSO block size");
    size_t nblocks = (size_t)((total_ + block_ - 1) / block_);
    index_.resize(nblocks + 1);
    f_.read((char*)index_.data(), (std::streamsize)(index_.size() * 4));
    if ((size_t)f_.gcount() != index_.size() * 4) return fail(err, "truncated CSO index");
    return true;
  }
  uint64_t size() const override { return total_; }
  bool read(uint64_t off, void* dst, size_t n) override {
    auto out = (uint8_t*)dst;
    while (n) {
      uint64_t blk = off / block_;
      if (blk + 1 >= index_.size()) return false;
      if (!load(blk)) return false;
      size_t in = (size_t)(off % block_);
      size_t take = std::min(n, (size_t)block_ - in);
      memcpy(out, cache_.data() + in, take);
      out += take, off += take, n -= take;
    }
    return true;
  }

 private:
  bool fail(std::string* err, const char* m) {
    if (err) *err = m;
    return false;
  }
  bool load(uint64_t blk) {
    if ((int64_t)blk == cached_) return true;
    uint32_t a = index_[blk], b = index_[blk + 1];
    bool plain = a & 0x80000000u;
    uint64_t pos = (uint64_t)(a & 0x7fffffffu) << align_;
    uint64_t end = (uint64_t)(b & 0x7fffffffu) << align_;
    std::vector<uint8_t> raw(plain ? block_ : (size_t)(end - pos));
    f_.clear();
    f_.seekg((std::streamoff)pos);
    f_.read((char*)raw.data(), (std::streamsize)raw.size());
    cache_.assign(block_, 0);
    if (plain) {
      memcpy(cache_.data(), raw.data(), std::min<size_t>(raw.size(), block_));
    } else {
      z_stream z{};
      if (inflateInit2(&z, -15) != Z_OK) return false;
      z.next_in = raw.data();
      z.avail_in = (uInt)raw.size();
      z.next_out = cache_.data();
      z.avail_out = block_;
      int r = inflate(&z, Z_FINISH);
      inflateEnd(&z);
      if (r != Z_STREAM_END && r != Z_OK && r != Z_BUF_ERROR) return false;
    }
    cached_ = (int64_t)blk;
    return true;
  }
  std::ifstream f_;
  uint64_t total_ = 0;
  uint32_t block_ = 2048;
  uint8_t align_ = 0;
  std::vector<uint32_t> index_;
  std::vector<uint8_t> cache_;
  int64_t cached_ = -1;
};

// CHD (MAME): DVD images (chdman createdvd, 2048-byte units) and single-track data CDs
// (createcd: 2448-byte frames, user data at 0 for MODE1, 16 for MODE1_RAW, 24 for MODE2 form 1).
class ChdDisc : public Disc {
 public:
  explicit ChdDisc(const fs::path& p) : path_(p) {}
  ~ChdDisc() override {
    if (chd_) chd_close(chd_);
    if (file_) fclose(file_);
  }
  bool open(std::string* err) {
    file_ = _wfopen(path_.c_str(), L"rb");
    if (!file_) return fail(err, "cannot open file");
    if (chd_open_file(file_, CHD_OPEN_READ, nullptr, &chd_) != CHDERR_NONE) {
      chd_ = nullptr;
      return fail(err, "w_chdbad");  // also a CHD that needs a parent (delta CHD)
    }
    const chd_header* h = chd_get_header(chd_);
    hunk_ = h->hunkbytes;
    unit_ = h->unitbytes;
    hunks_ = h->totalhunks;
    char meta[256] = {};
    uint32_t len = 0;
    bool cd = chd_get_metadata(chd_, CDROM_TRACK_METADATA2_TAG, 0, meta, sizeof meta - 1, &len, nullptr, nullptr) == CHDERR_NONE ||
              chd_get_metadata(chd_, CDROM_TRACK_METADATA_TAG, 0, meta, sizeof meta - 1, &len, nullptr, nullptr) == CHDERR_NONE;
    if (cd) {
      char extra[64] = {};
      uint32_t l2 = 0;
      if (chd_get_metadata(chd_, CDROM_TRACK_METADATA2_TAG, 1, extra, sizeof extra - 1, &l2, nullptr, nullptr) == CHDERR_NONE ||
          chd_get_metadata(chd_, CDROM_TRACK_METADATA_TAG, 1, extra, sizeof extra - 1, &l2, nullptr, nullptr) == CHDERR_NONE)
        return fail(err, "w_chdbad");  // several tracks: not a PSP image
      std::string m(meta);
      int frames = 0;
      if (auto f = m.find("FRAMES:"); f != std::string::npos) frames = atoi(m.c_str() + f + 7);
      if (m.find("TYPE:MODE1_RAW") != std::string::npos) data_ = 16;
      else if (m.find("TYPE:MODE1") != std::string::npos) data_ = 0;
      else if (m.find("TYPE:MODE2_FORM1") != std::string::npos) data_ = 0;
      else if (m.find("TYPE:MODE2_RAW") != std::string::npos) data_ = 24;
      else return fail(err, "w_chdbad");
      sectors_ = (uint64_t)frames;
    } else {
      if (unit_ != 2048) return fail(err, "w_chdbad");
      sectors_ = h->logicalbytes / 2048;
    }
    if (!hunk_ || !unit_ || hunk_ % unit_ != 0 || sectors_ * unit_ > (uint64_t)hunks_ * hunk_) return fail(err, "w_chdbad");
    buf_.resize(hunk_);
    return true;
  }
  uint64_t size() const override { return sectors_ * 2048; }
  bool read(uint64_t off, void* dst, size_t n) override {
    auto* out = (uint8_t*)dst;
    while (n) {
      uint64_t sec = off / 2048;
      uint32_t in = (uint32_t)(off % 2048);
      if (sec >= sectors_) return false;
      uint64_t pos = sec * unit_;
      uint32_t hunk = (uint32_t)(pos / hunk_);
      if ((int64_t)hunk != cached_) {
        if (chd_read(chd_, hunk, buf_.data()) != CHDERR_NONE) return false;
        cached_ = hunk;
      }
      size_t take = std::min<size_t>(n, 2048 - in);
      memcpy(out, buf_.data() + (pos % hunk_) + data_ + in, take);
      out += take;
      off += take;
      n -= take;
    }
    return true;
  }

 private:
  static bool fail(std::string* err, const char* e) {
    if (err) *err = e;
    return false;
  }
  fs::path path_;
  FILE* file_ = nullptr;
  chd_file* chd_ = nullptr;
  uint32_t hunk_ = 0, unit_ = 0, hunks_ = 0, data_ = 0;
  uint64_t sectors_ = 0;
  std::vector<uint8_t> buf_;
  int64_t cached_ = -1;
};

std::unique_ptr<Disc> open_disc(const fs::path& p, std::string* err) {
  std::string ext = lower(pathstr(p.extension()));
  if (ext == ".cso") {
    auto d = std::make_unique<CsoDisc>(p);
    if (!d->open(err)) return nullptr;
    return d;
  }
  if (ext == ".chd") {
    auto d = std::make_unique<ChdDisc>(p);
    if (!d->open(err)) return nullptr;
    return d;
  }
  auto d = std::make_unique<IsoDisc>(p);
  if (!d->good()) {
    if (err) *err = "cannot open file";
    return nullptr;
  }
  return d;
}

bool Disc::read_sectors(uint32_t lba, uint32_t count, std::string& out) {
  out.resize((size_t)count * 2048);
  return read((uint64_t)lba * 2048, out.data(), out.size());
}

bool Disc::find(const std::string& path, uint32_t& lba, uint32_t& fsize) {
  std::string pvd;
  if (!read_sectors(16, 1, pvd) || memcmp(pvd.data() + 1, "CD001", 5) != 0) return false;
  auto root = (const uint8_t*)pvd.data() + 156;
  uint32_t dir_lba = le32(root + 2), dir_size = le32(root + 10);
  auto parts = split(lower(path), '/');
  for (size_t pi = 0; pi < parts.size(); ++pi) {
    const std::string& want = parts[pi];
    if (want.empty()) continue;
    bool last = pi + 1 == parts.size();
    std::string dir;
    if (!read_sectors(dir_lba, (dir_size + 2047) / 2048, dir)) return false;
    bool found = false;
    size_t off = 0;
    while (off < dir.size()) {
      auto r = (const uint8_t*)dir.data() + off;
      uint8_t len = r[0];
      if (len == 0) {  // next sector
        off = (off / 2048 + 1) * 2048;
        continue;
      }
      uint8_t nlen = r[32];
      std::string name = lower(std::string((const char*)r + 33, nlen));
      if (auto semi = name.find(';'); semi != std::string::npos) name.resize(semi);
      bool is_dir = r[25] & 2;
      if (name == want && is_dir != last) {
        dir_lba = le32(r + 2);
        dir_size = le32(r + 10);
        found = true;
        break;
      }
      off += len;
    }
    if (!found) return false;
  }
  lba = dir_lba;
  fsize = dir_size;
  return true;
}

bool Disc::read_file(const std::string& path, std::string& out) {
  uint32_t lba, sz;
  if (!find(path, lba, sz)) return false;
  out.resize(sz);
  return read((uint64_t)lba * 2048, out.data(), sz);
}

std::map<std::string, std::string> parse_sfo(const std::string& data) {
  std::map<std::string, std::string> m;
  if (data.size() < 20 || memcmp(data.data(), "\0PSF", 4) != 0) return m;
  auto d = (const uint8_t*)data.data();
  uint32_t keys = le32(d + 8), vals = le32(d + 12), n = le32(d + 16);
  for (uint32_t i = 0; i < n && 20 + i * 16 + 16 <= data.size(); ++i) {
    auto e = d + 20 + i * 16;
    uint16_t koff = le16(e);
    uint16_t fmt = le16(e + 2);
    uint32_t len = le32(e + 4), voff = le32(e + 12);
    if (keys + koff >= data.size() || vals + voff + len > data.size()) continue;
    std::string key((const char*)d + keys + koff);
    if (fmt == 0x0404) {
      m[key] = std::to_string(le32(d + vals + voff));
    } else {
      std::string v((const char*)d + vals + voff, len);
      if (auto z = v.find('\0'); z != std::string::npos) v.resize(z);
      m[key] = v;
    }
  }
  return m;
}

struct Edition {
  const char* id;
  int game;
  const char* region;
};
static const Edition kEditions[] = {
    {"ULUS10584", 0, "r_us"}, {"ULES01557", 0, "r_eu"}, {"ULJM05759", 0, "r_jp"}, {"NPJH50329", 0, "r_jp"},
    {"ULJM06081", 1, "r_jp"}, {"NPJH50581", 1, "r_jp"},
};

DiscInfo inspect_disc(const fs::path& p) {
  DiscInfo info;
  std::string ext = lower(pathstr(p.extension()));
  info.format = ext == ".cso" ? "CSO" : ext == ".chd" ? "CHD" : "ISO";
  std::string err;
  auto disc = open_disc(p, &err);
  if (!disc) {
    info.error = err;
    return info;
  }
  info.size = disc->size();
  std::string sfo;
  if (!disc->read_file("/PSP_GAME/PARAM.SFO", sfo)) {
    info.error = "w_notpsp";
    return info;
  }
  auto m = parse_sfo(sfo);
  std::string id = m["DISC_ID"];
  info.title = m["TITLE"];
  std::string norm = replace_all(id, "-", "");
  info.disc_id = norm.size() == 9 ? norm.substr(0, 4) + "-" + norm.substr(4) : id;
  for (auto& e : kEditions)
    if (norm == e.id) {
      info.game = e.game;
      info.region = e.region;
    }
  std::string eboot;
  uint32_t lba, sz;
  if (disc->find("/PSP_GAME/SYSDIR/EBOOT.BIN", lba, sz)) {
    char magic[4] = {};
    disc->read((uint64_t)lba * 2048, magic, 4);
    info.eboot_encrypted = memcmp(magic, "\x7f" "ELF", 4) != 0;
  }
  if (info.game < 0) {
    info.error = "w_unknown";
    return info;
  }
  info.ok = true;
  return info;
}

bool convert_to_iso(Disc& d, const fs::path& out, const std::function<bool(double)>& progress, std::string* err) {
  std::ofstream f(out, std::ios::binary | std::ios::trunc);
  if (!f) {
    if (err) *err = "cannot write " + pathstr(out);
    return false;
  }
  std::vector<char> buf(1 << 20);
  uint64_t total = d.size();
  for (uint64_t off = 0; off < total; off += buf.size()) {
    size_t n = (size_t)std::min<uint64_t>(buf.size(), total - off);
    if (!d.read(off, buf.data(), n)) {
      if (err) *err = "read error";
      return false;
    }
    f.write(buf.data(), (std::streamsize)n);
    if (progress && !progress((double)(off + n) / total)) return false;
  }
  return (bool)f;
}

}  // namespace p2
