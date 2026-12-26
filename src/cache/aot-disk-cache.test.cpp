#include "aot-disk-cache.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;
using namespace b0lt::cache;

int main() {
  const std::string dir = "/tmp/b0lt_cache_unit_test";
  std::error_code ec;
  fs::remove_all(dir, ec);

  // Small 256-byte cap to verify LRU eviction deterministically
  AotDiskCache cache(dir, 256);

  const uint32_t isa_a715 = kIsaLrcpc2 | kIsaLse | kIsaLse2;
  const uint32_t isa_other = kIsaLse;

  CacheEntry e1{0x1111ull, isa_a715, 13, 1, std::string(100, 'A')};
  assert(!cache.lookup(e1.pe_hash, isa_a715).has_value()); // MISS
  assert(cache.store(e1));

  // HIT on matching hash + ISA
  const auto hit = cache.lookup(e1.pe_hash, isa_a715);
  assert(hit.has_value());
  assert(hit->assembly_payload == e1.assembly_payload);
  assert(hit->relaxed_ops == 13 && hit->kept_tso_ops == 1);

  // MISS on different ISA profile
  assert(!cache.lookup(e1.pe_hash, isa_other).has_value());

  // SMC invalidation removes entry cleanly
  assert(cache.invalidate_on_smc(e1.pe_hash, isa_a715));
  assert(!cache.lookup(e1.pe_hash, isa_a715).has_value());

  // LRU eviction: insert 3 entries of ~132 bytes each under 256-byte cap
  assert(cache.store({0x2001ull, isa_a715, 5, 1, std::string(100, 'B')}));
  std::this_thread::sleep_for(std::chrono::milliseconds(15));
  assert(cache.store({0x2002ull, isa_a715, 6, 1, std::string(100, 'C')}));
  std::this_thread::sleep_for(std::chrono::milliseconds(15));
  assert(cache.store({0x2003ull, isa_a715, 7, 1, std::string(100, 'D')}));

  // Oldest (0x2001) must have been evicted; newest (0x2003) must remain
  assert(!cache.lookup(0x2001ull, isa_a715).has_value());
  assert(cache.lookup(0x2003ull, isa_a715).has_value());

  fs::remove_all(dir, ec);
  std::cout << "[PASS] aot-disk-cache.test (HIT/MISS, ISA key, SMC invalidation, LRU eviction)\n";
  return 0;
}
