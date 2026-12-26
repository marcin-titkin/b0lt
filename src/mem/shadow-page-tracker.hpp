#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>

namespace b0lt::mem {

constexpr uint64_t kWinPageSize  = 4096ull;   // 4 KB Windows/x86 granularity
constexpr uint64_t kHostPageSize = 16384ull;  // 16 KB Android 15/16+ host page
constexpr size_t   kSubPagesPerHost = 4;

// Bitflags for a 4 KB Windows virtual page (VirtualProtect / PE section).
constexpr uint8_t kPermNone  = 0;
constexpr uint8_t kPermRead  = 1u << 0;
constexpr uint8_t kPermWrite = 1u << 1;
constexpr uint8_t kPermExec  = 1u << 2;
constexpr uint8_t kPermGuard = 1u << 3; // Windows PAGE_GUARD (one-shot trap)

// Host mprotect() flags (POSIX PROT_* compatible).
constexpr uint8_t kHostProtNone  = 0;
constexpr uint8_t kHostProtRead  = 1u << 0;
constexpr uint8_t kHostProtWrite = 1u << 1;
constexpr uint8_t kHostProtExec  = 1u << 2;

enum class AccessKind : uint8_t {
  Read = 0,
  Write = 1,
  Exec = 2
};

enum class FaultAction : uint8_t {
  Allow = 0,
  EmulateOrSingleStepWrite = 1, // Valid write to .data subpage sharing a 16KB page with .text
  SmcDetectedInvalidateAot = 2, // Write to .text / AOT-cached subpage -> invalidate cache & JIT fallback
  GuardPageTrap = 3,            // One-shot PAGE_GUARD hit -> deliver STATUS_GUARD_PAGE_VIOLATION
  AccessViolation = 4           // Illegal access -> deliver STATUS_ACCESS_VIOLATION
};

struct SubPageMeta {
  uint8_t win_perms = kPermNone;
  bool has_aot_code = false;
  uint64_t aot_pe_hash = 0;
};

struct HostPage16K {
  std::array<SubPageMeta, kSubPagesPerHost> subpages{};
  uint8_t host_prot = kHostProtNone;
};

struct FaultResolution {
  FaultAction action = FaultAction::AccessViolation;
  uint64_t invalidated_pe_hash = 0;
  uint8_t updated_host_prot = kHostProtNone;
};

// Tracks 4 KB Windows VirtualProtect permissions inside 16 KB Android host pages
// without ever degrading mixed pages to permanent RWX (enforces W^X and SMC write-watch).
class ShadowPageTracker {
 public:
  // Sets Windows 4 KB permissions for [addr, addr + size) and recomputes host 16 KB protections.
  void virtual_protect(uint64_t addr, uint64_t size, uint8_t win_perms);

  // Marks a 4 KB range as containing AOT-compiled code so writes trigger SMC invalidation.
  void register_aot_region(uint64_t addr, uint64_t size, uint64_t pe_hash);

  // Returns the W^X-safe host 16 KB mprotect() mask for the host page containing addr.
  uint8_t host_prot_for(uint64_t addr) const;

  // Resolves a SIGSEGV fault at fault_addr for the given access kind.
  FaultResolution handle_fault(uint64_t fault_addr, AccessKind kind);

 private:
  static uint64_t host_page_base(uint64_t addr) { return addr & ~(kHostPageSize - 1ull); }
  static size_t subpage_index(uint64_t addr) {
    return static_cast<size_t>((addr & (kHostPageSize - 1ull)) / kWinPageSize);
  }
  static uint8_t compute_safe_host_prot(const HostPage16K& page);

  std::unordered_map<uint64_t, HostPage16K> pages_;
};

} // namespace b0lt::mem
