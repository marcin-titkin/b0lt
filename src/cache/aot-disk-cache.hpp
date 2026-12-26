#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace b0lt::cache {

// Bitmask of host ARM64 ISA features baked into cache key (prevents cross-CPU mismatch).
constexpr uint32_t kIsaLrcpc2 = 1u << 0; // FEAT_LRCPC2 (ldapur/stlur)
constexpr uint32_t kIsaLse    = 1u << 1; // FEAT_LSE (ldaddal)
constexpr uint32_t kIsaLse2   = 1u << 2; // FEAT_LSE2 (16B unaligned atomics)
constexpr uint32_t kIsaFlagM2 = 1u << 3; // FEAT_FlagM2
constexpr uint32_t kIsaSve2   = 1u << 4; // FEAT_SVE2

struct CacheEntry {
  uint64_t pe_hash = 0;
  uint32_t isa_mask = 0;
  uint32_t relaxed_ops = 0;
  uint32_t kept_tso_ops = 0;
  std::string assembly_payload;
};

struct CacheStats {
  uint64_t total_bytes = 0;
  uint32_t entry_count = 0;
  uint32_t evicted_count = 0;
};

// Computes deterministic 64-bit FNV-1a content hash for PE binary bytes.
uint64_t hash_pe_bytes(const std::vector<uint8_t>& bytes);

// Persistent offline AOT disk cache with strict byte cap (LRU eviction) and SMC invalidation.
class AotDiskCache {
 public:
  explicit AotDiskCache(std::string cache_dir, uint64_t max_bytes = 1024ull * 1024ull * 1024ull);

  std::optional<CacheEntry> lookup(uint64_t pe_hash, uint32_t isa_mask) const;
  bool store(const CacheEntry& entry);
  bool invalidate_on_smc(uint64_t pe_hash, uint32_t isa_mask);
  CacheStats enforce_capacity_limit();

 private:
  std::string entry_path(uint64_t pe_hash, uint32_t isa_mask) const;

  std::string cache_dir_;
  uint64_t max_bytes_;
};

} // namespace b0lt::cache
