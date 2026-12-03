// SHA-1 and SHA-256 (streaming), for ISO and patch verification.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "util.h"

namespace p2 {

struct Sha1 {
  uint32_t h[5];
  uint64_t len = 0;
  uint8_t buf[64];
  size_t n = 0;
  Sha1();
  void update(const void* data, size_t size);
  std::string hex();
 private:
  void block(const uint8_t* p);
};

struct Sha256 {
  uint32_t h[8];
  uint64_t len = 0;
  uint8_t buf[64];
  size_t n = 0;
  Sha256();
  void update(const void* data, size_t size);
  std::string hex();
 private:
  void block(const uint8_t* p);
};

// Hashes a file; progress(0..1) is called regularly and may return false to cancel.
bool hash_file(const fs::path& p, std::string* sha1, std::string* sha256,
               const std::function<bool(double)>& progress = {});

}  // namespace p2
