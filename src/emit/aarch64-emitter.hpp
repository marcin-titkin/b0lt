#pragma once

#include "../ir/micro-ir.hpp"

#include <string>

namespace b0lt::emit {

enum class EmitMode : uint8_t {
  FullTso = 0,        // Every Load64/Store64 uses LRCPC2 TSO (ldapur/stlur)
  UnsafeNoTso = 1,    // Every Load64/Store64 uses plain relaxed ldr/str
  SafeRelaxedTso = 2  // Uses per-instruction TsoPolicy from Safe TSO Elision pass
};

struct EmitStats {
  uint32_t tso_mem_insts = 0;
  uint32_t relaxed_mem_insts = 0;
  uint32_t atomic_insts = 0;
};

struct EmitResult {
  std::string assembly;
  EmitStats stats;
};

// Emits AAPCS64-compliant AArch64 assembly (ARMv8.4-a + FEAT_LRCPC2 + FEAT_LSE)
// for the given function under the requested symbol name and TSO emission mode.
EmitResult emit_aarch64_function(const ir::Function& fn,
                                 const std::string& symbol_name,
                                 EmitMode mode);

} // namespace b0lt::emit
