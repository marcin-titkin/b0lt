#include "aot-disk-cache.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace b0lt::cache {

namespace {

constexpr uint32_t kCacheMagic = 0x544C3042u; // "B0LT"
constexpr uint32_t kCacheVersion = 1u;

struct DiskHeader {
  uint32_t magic;
  uint32_t version;
  uint64_t pe_hash;
  uint32_t isa_mask;
  uint32_t relaxed_ops;
  uint32_t kept_tso_ops;
  uint32_t payload_size;
};

} // namespace

uint64_t hash_pe_bytes(const std::vector<uint8_t>& bytes) {
  uint64_t h = 14695981039346656037ull;
  for (uint8_t b : bytes) {
    h ^= static_cast<uint64_t>(b);
    h *= 1099511628211ull;
  }
  return h;
}

AotDiskCache::AotDiskCache(std::string cache_dir, uint64_t max_bytes)
    : cache_dir_(std::move(cache_dir)), max_bytes_(max_bytes) {
  std::error_code ec;
  fs::create_directories(cache_dir_, ec);
}

std::string AotDiskCache::entry_path(uint64_t pe_hash, uint32_t isa_mask) const {
  std::ostringstream oss;
  oss << cache_dir_ << "/" << std::hex << std::setw(16) << std::setfill('0') << pe_hash
      << "_isa" << std::setw(8) << isa_mask << ".b0lt";
  return oss.str();
}

std::optional<CacheEntry> AotDiskCache::lookup(uint64_t pe_hash, uint32_t isa_mask) const {
  const std::string path = entry_path(pe_hash, isa_mask);
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;

  DiskHeader hdr{};
  if (!in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr))) return std::nullopt;
  if (hdr.magic != kCacheMagic || hdr.version != kCacheVersion ||
      hdr.pe_hash != pe_hash || hdr.isa_mask != isa_mask) {
    return std::nullopt;
  }
  if (hdr.payload_size > 64u * 1024u * 1024u) return std::nullopt;

  CacheEntry entry;
  entry.pe_hash = hdr.pe_hash;
  entry.isa_mask = hdr.isa_mask;
  entry.relaxed_ops = hdr.relaxed_ops;
  entry.kept_tso_ops = hdr.kept_tso_ops;
  entry.assembly_payload.resize(hdr.payload_size);
  if (hdr.payload_size > 0 &&
      !in.read(entry.assembly_payload.data(), static_cast<std::streamsize>(hdr.payload_size))) {
    return std::nullopt;
  }

  // Touch mtime for LRU tracking
  std::error_code ec;
  fs::last_write_time(path, fs::file_time_type::clock::now(), ec);
  return entry;
}

bool AotDiskCache::store(const CacheEntry& entry) {
  std::error_code ec;
  fs::create_directories(cache_dir_, ec);
  const std::string path = entry_path(entry.pe_hash, entry.isa_mask);
  const std::string tmp_path = path + ".tmp";

  DiskHeader hdr{};
  hdr.magic = kCacheMagic;
  hdr.version = kCacheVersion;
  hdr.pe_hash = entry.pe_hash;
  hdr.isa_mask = entry.isa_mask;
  hdr.relaxed_ops = entry.relaxed_ops;
  hdr.kept_tso_ops = entry.kept_tso_ops;
  hdr.payload_size = static_cast<uint32_t>(entry.assembly_payload.size());

  {
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    if (hdr.payload_size > 0) {
      out.write(entry.assembly_payload.data(), static_cast<std::streamsize>(hdr.payload_size));
    }
    if (!out.good()) return false;
  }

  fs::rename(tmp_path, path, ec);
  if (ec) {
    fs::remove(tmp_path, ec);
    return false;
  }

  enforce_capacity_limit();
  return true;
}

bool AotDiskCache::invalidate_on_smc(uint64_t pe_hash, uint32_t isa_mask) {
  std::error_code ec;
  return fs::remove(entry_path(pe_hash, isa_mask), ec);
}

CacheStats AotDiskCache::enforce_capacity_limit() {
  CacheStats stats{};
  struct FileRec {
    fs::path path;
    uint64_t size;
    fs::file_time_type mtime;
  };
  std::vector<FileRec> files;
  std::error_code ec;

  for (const auto& de : fs::directory_iterator(cache_dir_, ec)) {
    if (!de.is_regular_file(ec) || de.path().extension() != ".b0lt") continue;
    const uint64_t sz = de.file_size(ec);
    const auto mt = de.last_write_time(ec);
    files.push_back({de.path(), sz, mt});
    stats.total_bytes += sz;
  }

  std::sort(files.begin(), files.end(),
            [](const FileRec& a, const FileRec& b) { return a.mtime < b.mtime; });

  size_t idx = 0;
  while (stats.total_bytes > max_bytes_ && idx < files.size()) {
    if (fs::remove(files[idx].path, ec)) {
      stats.total_bytes -= files[idx].size;
      ++stats.evicted_count;
    }
    ++idx;
  }

  stats.entry_count = static_cast<uint32_t>(files.size() - stats.evicted_count);
  return stats;
}

} // namespace b0lt::cache
