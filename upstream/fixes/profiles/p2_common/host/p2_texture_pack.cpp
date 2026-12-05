#include "p2_texture_pack.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

#if defined(P2_HAS_SDL3)
#include <SDL3/SDL.h>
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#endif

namespace p2_psp::gpu {
namespace {

// Self-contained XXH32 & XXH64 matching standard xxHash / PPSSPP texture hashing.
constexpr std::uint32_t kXxh32Prime1 = 0x9E3779B1u;
constexpr std::uint32_t kXxh32Prime2 = 0x85EBCA77u;
constexpr std::uint32_t kXxh32Prime3 = 0xC2B2AE3Du;
constexpr std::uint32_t kXxh32Prime4 = 0x27D4EB2Fu;
constexpr std::uint32_t kXxh32Prime5 = 0x165667B1u;

constexpr std::uint64_t kXxh64Prime1 = 0x9E3779B185EBCA87ull;
constexpr std::uint64_t kXxh64Prime2 = 0xC2B2AE3D27D4EB4Full;
constexpr std::uint64_t kXxh64Prime3 = 0x165667B19E3779F9ull;
constexpr std::uint64_t kXxh64Prime4 = 0x85EBCA77C2B2AE63ull;
constexpr std::uint64_t kXxh64Prime5 = 0x27D4EB2F165667C5ull;

[[nodiscard]] inline std::uint32_t read_u32(const std::uint8_t *p) noexcept {
    std::uint32_t v{};
    std::memcpy(&v, p, 4);
    return v;
}

[[nodiscard]] inline std::uint64_t read_u64(const std::uint8_t *p) noexcept {
    std::uint64_t v{};
    std::memcpy(&v, p, 8);
    return v;
}

[[nodiscard]] std::uint32_t xxh32(const void *input, std::size_t len, std::uint32_t seed = 0u) noexcept {
    const auto *p = static_cast<const std::uint8_t *>(input);
    const auto *const end = p + len;
    std::uint32_t h32{};
    if (len >= 16u) {
        const auto *const limit = end - 16u;
        std::uint32_t v1 = seed + kXxh32Prime1 + kXxh32Prime2;
        std::uint32_t v2 = seed + kXxh32Prime2;
        std::uint32_t v3 = seed;
        std::uint32_t v4 = seed - kXxh32Prime1;
        do {
            v1 = std::rotl(v1 + read_u32(p) * kXxh32Prime2, 13) * kXxh32Prime1; p += 4;
            v2 = std::rotl(v2 + read_u32(p) * kXxh32Prime2, 13) * kXxh32Prime1; p += 4;
            v3 = std::rotl(v3 + read_u32(p) * kXxh32Prime2, 13) * kXxh32Prime1; p += 4;
            v4 = std::rotl(v4 + read_u32(p) * kXxh32Prime2, 13) * kXxh32Prime1; p += 4;
        } while (p <= limit);
        h32 = std::rotl(v1, 1) + std::rotl(v2, 7) + std::rotl(v3, 12) + std::rotl(v4, 18);
    } else {
        h32 = seed + kXxh32Prime5;
    }
    h32 += static_cast<std::uint32_t>(len);
    while (p + 4 <= end) {
        h32 = std::rotl(h32 + read_u32(p) * kXxh32Prime3, 17) * kXxh32Prime4;
        p += 4;
    }
    while (p < end) {
        h32 = std::rotl(h32 + (*p) * kXxh32Prime5, 11) * kXxh32Prime1;
        ++p;
    }
    h32 ^= h32 >> 15;
    h32 *= kXxh32Prime2;
    h32 ^= h32 >> 13;
    h32 *= kXxh32Prime3;
    h32 ^= h32 >> 16;
    return h32;
}

[[nodiscard]] inline std::uint64_t xxh64_round(std::uint64_t acc, std::uint64_t input) noexcept {
    acc += input * kXxh64Prime2;
    acc = std::rotl(acc, 31);
    acc *= kXxh64Prime1;
    return acc;
}

[[nodiscard]] inline std::uint64_t xxh64_merge_round(std::uint64_t acc, std::uint64_t val) noexcept {
    val = xxh64_round(0u, val);
    acc ^= val;
    acc = acc * kXxh64Prime1 + kXxh64Prime4;
    return acc;
}

[[nodiscard]] std::uint64_t xxh64(const void *input, std::size_t len, std::uint64_t seed = 0ull) noexcept {
    const auto *p = static_cast<const std::uint8_t *>(input);
    const auto *const end = p + len;
    std::uint64_t h64{};
    if (len >= 32u) {
        const auto *const limit = end - 32u;
        std::uint64_t v1 = seed + kXxh64Prime1 + kXxh64Prime2;
        std::uint64_t v2 = seed + kXxh64Prime2;
        std::uint64_t v3 = seed;
        std::uint64_t v4 = seed - kXxh64Prime1;
        do {
            v1 = xxh64_round(v1, read_u64(p)); p += 8;
            v2 = xxh64_round(v2, read_u64(p)); p += 8;
            v3 = xxh64_round(v3, read_u64(p)); p += 8;
            v4 = xxh64_round(v4, read_u64(p)); p += 8;
        } while (p <= limit);
        h64 = std::rotl(v1, 1) + std::rotl(v2, 7) + std::rotl(v3, 12) + std::rotl(v4, 18);
        h64 = xxh64_merge_round(h64, v1);
        h64 = xxh64_merge_round(h64, v2);
        h64 = xxh64_merge_round(h64, v3);
        h64 = xxh64_merge_round(h64, v4);
    } else {
        h64 = seed + kXxh64Prime5;
    }
    h64 += static_cast<std::uint64_t>(len);
    while (p + 8 <= end) {
        h64 ^= xxh64_round(0u, read_u64(p));
        h64 = std::rotl(h64, 27) * kXxh64Prime1 + kXxh64Prime4;
        p += 8;
    }
    while (p + 4 <= end) {
        h64 ^= static_cast<std::uint64_t>(read_u32(p)) * kXxh64Prime1;
        h64 = std::rotl(h64, 23) * kXxh64Prime2 + kXxh64Prime3;
        p += 4;
    }
    while (p < end) {
        h64 ^= static_cast<std::uint64_t>(*p) * kXxh64Prime5;
        h64 = std::rotl(h64, 11) * kXxh64Prime1;
        ++p;
    }
    h64 ^= h64 >> 33;
    h64 *= kXxh64Prime2;
    h64 ^= h64 >> 29;
    h64 *= kXxh64Prime3;
    h64 ^= h64 >> 32;
    return h64;
}

[[nodiscard]] std::string to_lower_trim(std::string s) {
    std::size_t b = 0u;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1u]))) --e;
    s = s.substr(b, e - b);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

[[nodiscard]] std::uint32_t texture_data_bytes(const TextureState &tex) noexcept {
    const std::uint32_t stride = tex.buffer_width != 0u ? tex.buffer_width : tex.width;
    const std::uint32_t h = tex.height;
    switch (tex.format) {
    case TextureFormat::Clut4: return (stride * h) / 2u;
    case TextureFormat::Clut8: return stride * h;
    case TextureFormat::Rgba5650:
    case TextureFormat::Rgba5551:
    case TextureFormat::Rgba4444:
    case TextureFormat::Clut16: return stride * h * 2u;
    case TextureFormat::Rgba8888:
    case TextureFormat::Clut32: return stride * h * 4u;
    case TextureFormat::Dxt1: return ((tex.width + 3u) / 4u) * ((tex.height + 3u) / 4u) * 8u;
    case TextureFormat::Dxt3:
    case TextureFormat::Dxt5: return ((tex.width + 3u) / 4u) * ((tex.height + 3u) / 4u) * 16u;
    default: return stride * h * 2u;
    }
}

[[nodiscard]] std::uint32_t log2_pow2(std::uint32_t v) noexcept {
    std::uint32_t r = 0u;
    while (v > 1u) {
        v >>= 1u;
        ++r;
    }
    return r;
}

[[nodiscard]] std::string hex16(std::uint64_t v) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(v));
    return std::string(buf);
}

[[nodiscard]] std::string hex8(std::uint32_t v) {
    char buf[9];
    std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned int>(v));
    return std::string(buf);
}

[[nodiscard]] bool is_hex_string(const std::string &s) {
    if (s.empty()) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

} // namespace

void compute_texture_pack_keys(const GuestMemory &memory, const TextureState &tex, std::string &full_key_xxh64,
    std::string &ignore_addr_key, std::string &data_hash_key, std::string &clut_data_key) {
    const std::uint32_t bytes = texture_data_bytes(tex);
    std::uint32_t data_hash = 0u;
    if (bytes > 0u && tex.address != 0u && memory.contains(tex.address, bytes)) {
        if (const std::uint8_t *ptr = memory.raw_pointer(tex.address, bytes)) {
            const std::uint64_t h64 = xxh64(ptr, bytes);
            data_hash = static_cast<std::uint32_t>(h64 ^ (h64 >> 32u));
        }
    }
    std::uint32_t clut_hash = 0u;
    const bool is_clut = tex.format == TextureFormat::Clut4 || tex.format == TextureFormat::Clut8 ||
                         tex.format == TextureFormat::Clut16 || tex.format == TextureFormat::Clut32;
    if (is_clut && tex.clut_address != 0u) {
        const std::uint32_t cbytes = tex.clut_max_bytes != 0u ? tex.clut_max_bytes
                                     : (tex.format == TextureFormat::Clut4 ? 32u : 512u);
        if (memory.contains(tex.clut_address, cbytes)) {
            if (const std::uint8_t *cptr = memory.raw_pointer(tex.clut_address, cbytes)) {
                clut_hash = xxh32(cptr, cbytes, 0xC001D00Du);
            }
        }
    }
    const std::uint32_t dim_word = (log2_pow2(tex.height) << 8u) | log2_pow2(tex.width);
    const std::uint32_t low_word = (clut_hash ^ dim_word) | (static_cast<std::uint32_t>(tex.format) << 16u);
    const std::uint64_t full_cache = (static_cast<std::uint64_t>(tex.address & 0x0FFFFFFFu) << 32u) | low_word;
    const std::uint64_t no_addr_cache = static_cast<std::uint64_t>(low_word);

    data_hash_key = hex8(data_hash);
    clut_data_key = hex8(clut_hash ^ data_hash);
    ignore_addr_key = hex16(no_addr_cache) + data_hash_key;
    full_key_xxh64 = hex16(full_cache) + data_hash_key;
}

// [local P2 FR] PPSSPP v1.18 key, ported from GPU/Common/TextureReplacer.cpp (ComputeHash), TextureCacheCommon.h
// (TexCacheEntry::CacheKey), TextureCacheD3D11.cpp (UpdateCurrentClut) and TextureDecoder.cpp (GetTextureBufw).
// The upstream key above differs on every point (seed 0, h64^(h64>>32), format in the key, CLUT seed, no reduceHash),
// so PPSSPP packs never matched.
std::string compute_ppsspp_pack_key(const GuestMemory &memory, const TextureState &tex, bool ignore_address, bool use_xxh32,
    float reduce_factor, std::uint32_t height_override) {
    static constexpr std::uint8_t kBpp[11] = {16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8};
    const auto fmt = static_cast<std::uint32_t>(tex.format);
    if (fmt > 10u) return {};
    const std::uint32_t bpp = kBpp[fmt];
    // GetTextureBufw: align down to 16 bytes, wrap at 2048, minimum 16 bytes (DXT: raw value).
    std::uint32_t bufw = tex.buffer_width & (fmt >= 8u ? 0x7FFu : (0x7FFu & ~((128u / bpp) - 1u)));
    if (bufw == 0u) bufw = 128u / bpp;
    const std::uint32_t w = tex.width;
    const std::uint32_t h = height_override != 0u ? height_override : tex.height;
    if (w == 0u || h == 0u || tex.address == 0u) return {};

    auto hash_bytes = [&](const std::uint8_t *p, std::uint32_t n) -> std::uint32_t {
        return use_xxh32 ? xxh32(p, n, 0xBACD7814u) : static_cast<std::uint32_t>(xxh64(p, n, 0xBACD7814ull));
    };
    std::uint32_t data_hash = 0u;
    if (bufw <= w) {
        const std::uint32_t total_pixels = bufw * h + (w - bufw);
        const auto size = static_cast<std::uint32_t>(static_cast<float>((bpp * total_pixels) / 8u) * reduce_factor);
        if (!memory.contains(tex.address, size)) return {};
        const std::uint8_t *p = memory.raw_pointer(tex.address, size);
        if (p == nullptr) return {};
        data_hash = hash_bytes(p, size);
    } else {
        const auto line = static_cast<std::uint32_t>(static_cast<float>((bpp * w) / 8u) * reduce_factor);
        const std::uint32_t stride = (bpp * bufw) / 8u;
        if (!memory.contains(tex.address, stride * (h - 1u) + line)) return {};
        for (std::uint32_t y = 0; y < h; ++y) {
            const std::uint8_t *p = memory.raw_pointer(tex.address + y * stride, line);
            if (p == nullptr) return {};
            data_hash = (data_hash * 11u) ^ hash_bytes(p, line);
        }
    }

    // CacheKey: (addr << 32) | dim, XOR (clutHash ^ clut format word) for CLUT formats.
    std::uint64_t cache_key = (log2_pow2(tex.height) << 8u) | log2_pow2(tex.width);
    if (fmt >= 4u && fmt <= 7u) {
        const std::uint32_t base_entries = ((tex.clut_format_word >> 16u) & 0x1Fu) << 4u;
        const std::uint32_t base_bytes = base_entries * ((tex.clut_format_word & 3u) == 3u ? 4u : 2u);
        const std::uint32_t clut_bytes = std::min(tex.clut_load_bytes + base_bytes, tex.clut_max_bytes);
        std::uint32_t clut_hash = 0u;
        if (clut_bytes != 0u && memory.contains(tex.clut_address, clut_bytes)) {
            if (const std::uint8_t *cp = memory.raw_pointer(tex.clut_address, clut_bytes)) {
                clut_hash = xxh32(cp, clut_bytes, 0xC0108888u);
            }
        }
        cache_key ^= static_cast<std::uint64_t>(clut_hash ^ tex.clut_format_word);
    }
    if (!ignore_address) cache_key |= static_cast<std::uint64_t>(tex.address & 0x3FFFFFFFu) << 32u;
    return hex16(cache_key) + hex8(data_hash);
}

TexturePackManager::~TexturePackManager() {
    shutdown();
}

void TexturePackManager::initialize(const std::string &game_title) {
    shutdown();
    std::error_code ec;
    std::filesystem::path base = std::filesystem::current_path(ec);
#if defined(P2_HAS_SDL3)
    if (const char *sdl_base = SDL_GetBasePath(); sdl_base != nullptr && sdl_base[0] != '\0') {
        base = std::filesystem::path(sdl_base);
    }
#endif
    textures_root_ = base / "textures";
    dump_root_ = textures_root_ / "dump";
    dump_enabled_ = (std::getenv("P2_DUMP_TEXTURES") != nullptr);

    hash_map_.clear();
    entries_.clear();
    dumped_keys_.clear();

    // Scan <exe_dir>/textures and optional user Documents/Persona2/textures (with game-ID subfolders).
    auto scan_with_subfolders = [this, &game_title](const std::filesystem::path &dir) {
        scan_directory_root(dir);
        if (game_title.find("Innocent Sin") != std::string::npos) {
            scan_directory_root(dir / "ULUS10584");
        } else if (game_title.find("Eternal Punishment") != std::string::npos) {
            scan_directory_root(dir / "NPJH50581");
            scan_directory_root(dir / "ULUS10585");
        }
    };
    scan_with_subfolders(textures_root_);
    if (const char *user_home = std::getenv("USERPROFILE"); user_home != nullptr && user_home[0] != '\0') {
        scan_with_subfolders(std::filesystem::path(user_home) / "Documents" / "Persona2" / "textures");
    } else if (const char *unix_home = std::getenv("HOME"); unix_home != nullptr && unix_home[0] != '\0') {
        scan_with_subfolders(std::filesystem::path(unix_home) / "Documents" / "Persona2" / "textures");
    }

    if (!hash_map_.empty()) {
        stop_workers_ = false;
        const std::size_t worker_count = 2u;
        for (std::size_t i = 0; i < worker_count; ++i) {
            workers_.emplace_back([this]() { worker_loop(); });
        }
        std::cout << "[texpack] Loaded " << hash_map_.size() << " HD texture mappings from "
                  << textures_root_.string() << "\n";
    }
    initialized_ = true;
}

void TexturePackManager::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_workers_ = true;
        decode_queue_.clear();
    }
    cv_.notify_all();
    for (auto &t : workers_) {
        if (t.joinable()) t.join();
    }
    workers_.clear();
    hash_map_.clear();
    entries_.clear();
    initialized_ = false;
}

void TexturePackManager::scan_directory_root(const std::filesystem::path &root) {
    std::error_code ec;
    if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) return;

    const auto ini = root / "textures.ini";
    if (std::filesystem::exists(ini, ec)) {
        parse_textures_ini(ini, root);
    }

    for (const auto &entry : std::filesystem::recursive_directory_iterator(root, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        const auto rel = std::filesystem::relative(entry.path(), root, ec);
        if (!ec && !rel.empty() && to_lower_trim(rel.begin()->string()) == "dump") continue;
        std::string ext = to_lower_trim(entry.path().extension().string());
        if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp") continue;

        std::string stem = to_lower_trim(entry.path().stem().string());
        if (stem.size() == 24u || stem.size() == 16u || stem.size() == 8u) {
            if (!is_hex_string(stem)) continue;
        } else {
            continue;
        }
        if (hash_map_.contains(stem)) continue;
        PackEntry pe{};
        pe.path = entry.path();
        pe.id = static_cast<std::uint64_t>(entries_.size() + 1u);
        const std::size_t idx = entries_.size();
        entries_.push_back(std::move(pe));
        hash_map_[stem] = idx;
    }
}

void TexturePackManager::parse_textures_ini(const std::filesystem::path &ini_path, const std::filesystem::path &pack_root) {
    std::ifstream in(ini_path);
    if (!in) return;
    std::string section;
    std::string line;
    std::unordered_map<std::string, std::size_t> by_file;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto hash_pos = line.find('#');
        if (hash_pos != std::string::npos) line.resize(hash_pos);
        const std::string trimmed = to_lower_trim(line);
        if (trimmed.empty() || trimmed[0] == ';') continue;
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            section = trimmed.substr(1u, trimmed.size() - 2u);
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = to_lower_trim(line.substr(0u, eq));
        std::string v = line.substr(eq + 1u);
        while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin());
        while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.pop_back();

        if (section == "options") {
            if (k == "ignoreaddress") ignore_address_ = (to_lower_trim(v) == "true" || v == "1");
            // [local P2 FR] PPSSPP options that change the key (reduceHash = hash only the first half of the data).
            if (k == "hash") {
                const std::string hv = to_lower_trim(v);
                ppsspp_keys_ = (hv == "xxh64" || hv == "xxh32");
                ppsspp_xxh32_ = (hv == "xxh32");
            }
            if (k == "reducehash") reduce_hash_ = (to_lower_trim(v) == "true" || v == "1");
        } else if (section == "hashes" && !k.empty() && !v.empty()) {
            std::filesystem::path tex_path = pack_root / std::filesystem::path(v);
            std::error_code ec;
            if (!std::filesystem::exists(tex_path, ec)) continue;
            const std::string norm_path = tex_path.generic_string();
            auto it_file = by_file.find(norm_path);
            std::size_t idx{};
            if (it_file != by_file.end()) {
                idx = it_file->second;
            } else {
                PackEntry pe{};
                pe.path = std::move(tex_path);
                pe.id = static_cast<std::uint64_t>(entries_.size() + 1u);
                idx = entries_.size();
                entries_.push_back(std::move(pe));
                by_file.emplace(norm_path, idx);
            }
            hash_map_[k] = idx;
        }
    }
}

void TexturePackManager::worker_loop() {
#if defined(_WIN32)
    (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif
    for (;;) {
        std::size_t idx = 0u;
        std::filesystem::path file_path;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stop_workers_ || !decode_queue_.empty(); });
            if (stop_workers_) break;
            idx = decode_queue_.front();
            decode_queue_.pop_front();
            if (idx >= entries_.size()) continue;
            file_path = entries_[idx].path;
        }

        HdTextureImage decoded{};
        const bool ok = load_image_rgba(file_path, decoded);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (idx < entries_.size()) {
                if (ok) {
                    entries_[idx].image = std::move(decoded);
                    entries_[idx].state = PackEntry::State::Ready;
                } else {
                    entries_[idx].state = PackEntry::State::Failed;
                }
            }
        }
    }
#if defined(_WIN32)
    CoUninitialize();
#endif
}

bool TexturePackManager::lookup_or_queue(const GuestMemory &memory, const TextureState &tex, const std::uint32_t *decoded_rgba,
    const HdTextureImage *&out, std::uint64_t &out_pack_id) {
    (void)decoded_rgba;
    if (!enabled_ || hash_map_.empty()) return false;

    std::string full_key, ignore_addr_key, data_hash_key, clut_data_key;
    compute_texture_pack_keys(memory, tex, full_key, ignore_addr_key, data_hash_key, clut_data_key);

    std::size_t idx = SIZE_MAX;
    // [local P2 FR] PPSSPP-made packs: try PPSSPP's own key first (and the 272-line clamp PPSSPP applies to 512-tall textures).
    if (ppsspp_keys_) {
        const float reduce = reduce_hash_ ? reduce_hash_value_ : 1.0f;
        const int tries = tex.height == 512u ? 2 : 1;
        for (int t = 0; t < tries && idx == SIZE_MAX; ++t) {
            const std::string key =
                compute_ppsspp_pack_key(memory, tex, ignore_address_, ppsspp_xxh32_, reduce, t == 0 ? 0u : 272u);
            if (key.empty()) continue;
            // Some packs also list the data hash alone behind a zero cache key ("0000000000000000" + hash).
            for (const std::string &k : {key, std::string(16, '0') + key.substr(16)}) {
                if (const auto it = hash_map_.find(k); it != hash_map_.end()) {
                    idx = it->second;
                    break;
                }
            }
        }
    }
    // [local P2 FR] 512-tall textures: PPSSPP hashed max(272, highest V drawn) lines, which we do not track, so try every
    // height from 272 to 511 once per texture content and remember the outcome (Persona 2: legal screen, menu header font).
    // Only full keys (and the pack's own "16 zeros + hash" lines) are accepted. A data-hash-only match was tried and
    // removed: with reduceHash only the first half is hashed, so sprites whose first half is blank matched UI images
    // (green / pink squares on characters, reported in Eikichi's hideout).
    if (ppsspp_keys_ && idx == SIZE_MAX && tex.height == 512u) {
        const float reduce = reduce_hash_ ? reduce_hash_value_ : 1.0f;
        const std::string key512 = compute_ppsspp_pack_key(memory, tex, ignore_address_, ppsspp_xxh32_, reduce, 0u);
        if (!key512.empty()) {
            if (const auto it = tall_cache_.find(key512); it != tall_cache_.end()) {
                idx = it->second;
            } else {
                for (std::uint32_t hh = 273u; hh < 512u && idx == SIZE_MAX; ++hh) {
                    const std::string key = compute_ppsspp_pack_key(memory, tex, ignore_address_, ppsspp_xxh32_, reduce, hh);
                    for (const std::string &k : {key, std::string(16, '0') + key.substr(16)}) {
                        if (const auto it2 = hash_map_.find(k); it2 != hash_map_.end()) { idx = it2->second; break; }
                    }
                }
                if (tall_cache_.size() > 4096u) tall_cache_.clear(); // bound memory for ever-changing 512-tall buffers
                tall_cache_.emplace(key512, idx);
            }
        }
    }
    if (idx == SIZE_MAX)
    for (const std::string *cand : {&full_key, &ignore_addr_key, &clut_data_key, &data_hash_key}) {
        const auto it = hash_map_.find(*cand);
        if (it != hash_map_.end()) {
            idx = it->second;
            break;
        }
    }
    if (idx == SIZE_MAX) return false;
    // [local P2 FR] P2_TRACE_TEXPACK=1: log each pack image the first time it is used (to find a wrong replacement).
    static const bool trace = std::getenv("P2_TRACE_TEXPACK") != nullptr;
    if (trace && idx < entries_.size() && traced_.insert(idx).second) {
        std::cout << "[texpack] use " << entries_[idx].path.filename().string() << " for " << tex.width << "x" << tex.height
                  << " fmt=" << static_cast<int>(tex.format) << " addr=0x" << std::hex << tex.address << std::dec << std::endl;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (idx >= entries_.size()) return false;
    PackEntry &pe = entries_[idx];
    if (pe.state == PackEntry::State::Ready) {
        out = &pe.image; // [local P2 FR] no copy (entries_ is never resized after initialize, Ready images never change)
        out_pack_id = pe.id;
        return true;
    }
    if (pe.state == PackEntry::State::Unloaded) {
        pe.state = PackEntry::State::Queued;
        decode_queue_.push_back(idx);
        cv_.notify_one();
    }
    return false;
}

void TexturePackManager::maybe_dump_texture(const GuestMemory &memory, const TextureState &tex, const std::uint32_t *rgba) {
    if (!dump_enabled_ || rgba == nullptr || tex.width == 0u || tex.height == 0u) return;
    std::string full_key, ignore_addr_key, data_hash_key, clut_data_key;
    compute_texture_pack_keys(memory, tex, full_key, ignore_addr_key, data_hash_key, clut_data_key);
    // [local P2 FR] Name dumps like PPSSPP (xxh64, ignoreAddress, reduceHash) when a PPSSPP pack is loaded or
    // P2_DUMP_PPSSPP_KEYS is set, so dumped names can be compared with a PPSSPP textures.ini.
    if (ppsspp_keys_ || std::getenv("P2_DUMP_PPSSPP_KEYS") != nullptr) {
        const bool pp = ppsspp_keys_;
        std::string key = compute_ppsspp_pack_key(memory, tex, pp ? ignore_address_ : true, pp && ppsspp_xxh32_,
            (!pp || reduce_hash_) ? reduce_hash_value_ : 1.0f);
        if (!key.empty()) ignore_addr_key = std::move(key);
    }
    if (!dumped_keys_.insert(ignore_addr_key).second) return;

    std::error_code ec;
    std::filesystem::create_directories(dump_root_, ec);
    const std::filesystem::path out_path = dump_root_ / (ignore_addr_key + ".png");
    if (!std::filesystem::exists(out_path, ec)) {
        (void)save_image_png(out_path, static_cast<int>(tex.width), static_cast<int>(tex.height), rgba);
    }
}

bool TexturePackManager::load_image_rgba(const std::filesystem::path &path, HdTextureImage &out) {
#if !defined(_WIN32)
    (void)path;
    (void)out;
    return false;
#else
    IWICImagingFactory *factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || factory == nullptr) return false;

    IWICBitmapDecoder *decoder = nullptr;
    hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    IWICBitmapFrameDecode *frame = nullptr;
    if (SUCCEEDED(hr) && decoder != nullptr) {
        hr = decoder->GetFrame(0, &frame);
    }
    IWICFormatConverter *converter = nullptr;
    if (SUCCEEDED(hr) && frame != nullptr) {
        hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr) && converter != nullptr) {
            hr = converter->Initialize(
                frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
        }
    }

    UINT w = 0, h = 0;
    bool ok = false;
    if (SUCCEEDED(hr) && converter != nullptr && SUCCEEDED(converter->GetSize(&w, &h)) && w > 0u && h > 0u && w <= 4096u && h <= 4096u) {
        out.width = static_cast<int>(w);
        out.height = static_cast<int>(h);
        out.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        hr = converter->CopyPixels(nullptr, w * 4u, static_cast<UINT>(out.pixels.size() * 4u),
            reinterpret_cast<BYTE *>(out.pixels.data()));
        ok = SUCCEEDED(hr);
    }

    if (converter != nullptr) converter->Release();
    if (frame != nullptr) frame->Release();
    if (decoder != nullptr) decoder->Release();
    factory->Release();
    return ok;
#endif
}

bool TexturePackManager::save_image_png(const std::filesystem::path &path, int w, int h, const std::uint32_t *rgba) {
#if !defined(_WIN32)
    (void)path; (void)w; (void)h; (void)rgba;
    return false;
#else
    if (rgba == nullptr || w <= 0 || h <= 0) return false;
    IWICImagingFactory *factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || factory == nullptr) return false;

    IWICStream *stream = nullptr;
    IWICBitmapEncoder *encoder = nullptr;
    IWICBitmapFrameEncode *frame = nullptr;
    IPropertyBag2 *props = nullptr;
    bool ok = false;

    hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &props);
    if (SUCCEEDED(hr)) hr = frame->Initialize(props);
    if (SUCCEEDED(hr)) hr = frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h));
    if (SUCCEEDED(hr)) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppRGBA;
        hr = frame->SetPixelFormat(&fmt);
    }
    if (SUCCEEDED(hr)) {
        const UINT stride = static_cast<UINT>(w * 4);
        hr = frame->WritePixels(static_cast<UINT>(h), stride, stride * static_cast<UINT>(h),
            const_cast<BYTE *>(reinterpret_cast<const BYTE *>(rgba)));
    }
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) {
        hr = encoder->Commit();
        ok = SUCCEEDED(hr);
    }

    if (props != nullptr) props->Release();
    if (frame != nullptr) frame->Release();
    if (encoder != nullptr) encoder->Release();
    if (stream != nullptr) stream->Release();
    factory->Release();
    return ok;
#endif
}

} // namespace p2_psp::gpu
