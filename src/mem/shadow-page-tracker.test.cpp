#include "shadow-page-tracker.hpp"
#include "../cache/aot-disk-cache.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace b0lt::mem;
using namespace b0lt::cache;

int main() {
  ShadowPageTracker tracker;
  constexpr uint64_t kBase16K = 0x140000000ull;

  // Map 4 adjacent 4KB Windows sections inside ONE 16KB host page:
  //   +0x0000: .text  (RX, AOT-cached)
  //   +0x1000: .rdata (R--)
  //   +0x2000: .data  (RW-)
  //   +0x3000: stack guard (RW + PAGE_GUARD)
  tracker.virtual_protect(kBase16K + 0x0000, 4096, kPermRead | kPermExec);
  tracker.register_aot_region(kBase16K + 0x0000, 4096, 0xCAFEBABEull);
  tracker.virtual_protect(kBase16K + 0x1000, 4096, kPermRead);
  tracker.virtual_protect(kBase16K + 0x2000, 4096, kPermRead | kPermWrite);
  tracker.virtual_protect(kBase16K + 0x3000, 4096, kPermRead | kPermWrite | kPermGuard);

  // While guard page is active, host 16KB page MUST be PROT_NONE (never RWX!)
  assert(tracker.host_prot_for(kBase16K) == kHostProtNone);

  // 1. Touching the guard subpage triggers one-shot GuardPageTrap and clears guard bit.
  const auto g_res = tracker.handle_fault(kBase16K + 0x3010, AccessKind::Write);
  assert(g_res.action == FaultAction::GuardPageTrap);
  // Now host page transitions to R-X (W^X enforced: NEVER RWX despite .data being RW!)
  assert(g_res.updated_host_prot == (kHostProtRead | kHostProtExec));
  assert((g_res.updated_host_prot & kHostProtWrite) == 0);

  // 2. Writing to sibling .data subpage (+0x2000) resolves as EmulateOrSingleStepWrite (no SMC!)
  const auto d_res = tracker.handle_fault(kBase16K + 0x2040, AccessKind::Write);
  assert(d_res.action == FaultAction::EmulateOrSingleStepWrite);

  // 3. Writing to .rdata subpage (+0x1000) triggers AccessViolation.
  const auto r_res = tracker.handle_fault(kBase16K + 0x1008, AccessKind::Write);
  assert(r_res.action == FaultAction::AccessViolation);

  // 4. Writing to .text AOT-cached subpage (+0x0000) triggers SMC -> invalidates AotDiskCache!
  const std::string cdir = "/tmp/b0lt_smc_integration_test";
  std::error_code ec;
  std::filesystem::remove_all(cdir, ec);
  AotDiskCache cache(cdir, 1024 * 1024);
  assert(cache.store({0xCAFEBABEull, kIsaLrcpc2, 10, 1, "ldapur ..."}));
  assert(cache.lookup(0xCAFEBABEull, kIsaLrcpc2).has_value());

  const auto smc_res = tracker.handle_fault(kBase16K + 0x0020, AccessKind::Write);
  assert(smc_res.action == FaultAction::SmcDetectedInvalidateAot);
  assert(smc_res.invalidated_pe_hash == 0xCAFEBABEull);
  assert(cache.invalidate_on_smc(smc_res.invalidated_pe_hash, kIsaLrcpc2));
  assert(!cache.lookup(0xCAFEBABEull, kIsaLrcpc2).has_value());

  std::filesystem::remove_all(cdir, ec);
  std::cout << "[PASS] shadow-page-tracker.test (4KB-on-16KB W^X, Guard, .data, .rdata, SMC->Cache)\n";
  return 0;
}
