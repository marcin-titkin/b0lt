#include "shadow-page-tracker.hpp"

namespace b0lt::mem {

uint8_t ShadowPageTracker::compute_safe_host_prot(const HostPage16K& page) {
  bool any_read = false;
  bool any_write = false;
  bool any_exec = false;
  bool any_guard = false;
  bool any_aot = false;

  for (const auto& sp : page.subpages) {
    if (sp.win_perms & kPermGuard) any_guard = true;
    if (sp.win_perms & kPermRead)  any_read = true;
    if (sp.win_perms & kPermWrite) any_write = true;
    if (sp.win_perms & kPermExec)  any_exec = true;
    if (sp.has_aot_code)           any_aot = true;
  }

  // Any active guard subpage forces host PROT_NONE so accesses trap reliably.
  if (any_guard) {
    return kHostProtNone;
  }

  // Strict W^X + SMC write-watch: if any 4KB subpage is executable or holds AOT code,
  // NEVER grant host WRITE (use R-X write-watch so sibling .data writes or SMC trap cleanly).
  if (any_exec || any_aot) {
    return static_cast<uint8_t>(kHostProtRead | kHostProtExec);
  }

  uint8_t prot = kHostProtNone;
  if (any_read)  prot |= kHostProtRead;
  if (any_write) prot |= kHostProtWrite;
  return prot;
}

void ShadowPageTracker::virtual_protect(uint64_t addr, uint64_t size, uint8_t win_perms) {
  if (size == 0) return;
  const uint64_t start = addr & ~(kWinPageSize - 1ull);
  const uint64_t end = (addr + size + kWinPageSize - 1ull) & ~(kWinPageSize - 1ull);

  for (uint64_t p = start; p < end; p += kWinPageSize) {
    auto& host = pages_[host_page_base(p)];
    host.subpages[subpage_index(p)].win_perms = win_perms;
    host.host_prot = compute_safe_host_prot(host);
  }
}

void ShadowPageTracker::register_aot_region(uint64_t addr, uint64_t size, uint64_t pe_hash) {
  if (size == 0) return;
  const uint64_t start = addr & ~(kWinPageSize - 1ull);
  const uint64_t end = (addr + size + kWinPageSize - 1ull) & ~(kWinPageSize - 1ull);

  for (uint64_t p = start; p < end; p += kWinPageSize) {
    auto& host = pages_[host_page_base(p)];
    auto& sp = host.subpages[subpage_index(p)];
    sp.has_aot_code = true;
    sp.aot_pe_hash = pe_hash;
    host.host_prot = compute_safe_host_prot(host);
  }
}

uint8_t ShadowPageTracker::host_prot_for(uint64_t addr) const {
  const auto it = pages_.find(host_page_base(addr));
  if (it == pages_.end()) return kHostProtNone;
  return it->second.host_prot;
}

FaultResolution ShadowPageTracker::handle_fault(uint64_t fault_addr, AccessKind kind) {
  FaultResolution res{};
  const auto it = pages_.find(host_page_base(fault_addr));
  if (it == pages_.end()) {
    res.action = FaultAction::AccessViolation;
    return res;
  }

  auto& host = it->second;
  auto& sp = host.subpages[subpage_index(fault_addr)];

  // 1. Windows PAGE_GUARD is one-shot: clear the guard bit and deliver guard trap.
  if (sp.win_perms & kPermGuard) {
    sp.win_perms = static_cast<uint8_t>(sp.win_perms & ~kPermGuard);
    host.host_prot = compute_safe_host_prot(host);
    res.action = FaultAction::GuardPageTrap;
    res.updated_host_prot = host.host_prot;
    return res;
  }

  // 2. Write fault handling (mixed 16KB page write-watch & SMC detection)
  if (kind == AccessKind::Write) {
    if (sp.has_aot_code) {
      // Self-Modifying Code (e.g. Denuvo / unpacker) on AOT-cached 4KB page!
      res.invalidated_pe_hash = sp.aot_pe_hash;
      sp.has_aot_code = false;
      sp.aot_pe_hash = 0;
      if (sp.win_perms & kPermWrite) {
        host.host_prot = compute_safe_host_prot(host);
        res.action = FaultAction::SmcDetectedInvalidateAot;
        res.updated_host_prot = host.host_prot;
        return res;
      }
      // Write to non-writable .text without VirtualProtect(RW) is still SMC/AV.
      res.action = FaultAction::SmcDetectedInvalidateAot;
      res.updated_host_prot = host.host_prot;
      return res;
    }

    if (sp.win_perms & kPermWrite) {
      // Sibling .data subpage sharing a 16KB page with .text (host is R-X).
      res.action = FaultAction::EmulateOrSingleStepWrite;
      res.updated_host_prot = host.host_prot;
      return res;
    }

    res.action = FaultAction::AccessViolation;
    res.updated_host_prot = host.host_prot;
    return res;
  }

  // 3. Read / Exec checks (e.g., sibling of a guard page when host was PROT_NONE)
  if (kind == AccessKind::Read && (sp.win_perms & kPermRead)) {
    res.action = FaultAction::Allow;
    res.updated_host_prot = host.host_prot;
    return res;
  }
  if (kind == AccessKind::Exec && (sp.win_perms & kPermExec)) {
    res.action = FaultAction::Allow;
    res.updated_host_prot = host.host_prot;
    return res;
  }

  res.action = FaultAction::AccessViolation;
  res.updated_host_prot = host.host_prot;
  return res;
}

} // namespace b0lt::mem
