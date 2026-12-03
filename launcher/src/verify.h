// "Verify files": a prepared game folder against the manifest written when it was prepared.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "settings.h"
#include "util.h"

namespace p2 {

// sha256 of the executable sections of an ELF32: two EBOOTs with the same value run on the same exe
// (FR and EN patches only change data). Empty if the file is not an ELF.
std::string elf_code_hash(const fs::path& elf);

// {dir}/.p2manifest: size + SHA-1 of every file of the folder except saves (ms0/).
bool write_manifest(const fs::path& dir, const std::function<bool(double)>& progress = {});

struct VerifyResult {
  bool done = false;
  int files = 0;          // files checked
  bool adopted = false;   // no manifest yet: the folder passed the structural checks and one was written
  bool code_mismatch = false;  // the exe was compiled for another EBOOT: recompiling fixes it
  std::vector<std::pair<std::string, std::string>> problems;  // i18n key, detail (file name...)
};

struct VerifyJob {
  GameId game = GameId::IS;
  std::atomic<double> progress{0};
  std::atomic<bool> done{false};
  bool cancel = false;
  VerifyResult result;  // read once done
};
void start_verify(std::shared_ptr<VerifyJob> job, fs::path dir);

// Checks the files (manifest, or structure for folders prepared before manifests existed), the exe, and
// that the exe was built for this EBOOT. progress may return false to cancel.
VerifyResult verify_variant(GameId g, const fs::path& dir, const std::function<bool(double)>& progress = {});

}  // namespace p2
