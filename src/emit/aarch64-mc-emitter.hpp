#pragma once

#include "../ir/micro-ir.hpp"
#include "aarch64-emitter.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace b0lt::emit {

struct MachineCodeResult {
  bool ok = false;
  std::string error;
  std::vector<uint32_t> words; // Little-endian 32-bit AArch64 instructions
  EmitStats stats;

  std::vector<uint8_t> to_bytes() const;
};

// Emits raw, directly executable 32-bit AArch64 machine code (ARMv8.4-a + FEAT_LRCPC2)
// without any external assembler. Performs 2-pass branch offset patching.
MachineCodeResult emit_aarch64_machine_code(const ir::Function& fn, EmitMode mode);

} // namespace b0lt::emit
