#pragma once

#include "../ir/micro-ir.hpp"

#include <array>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace b0lt::tso {

enum class PtrKind : uint8_t {
  Bottom = 0,     // Unvisited
  StackSlot = 1,  // Exact RSP + slot_offset
  StackAny = 2,   // Stack-derived pointer with non-constant offset
  NonStack = 3    // Heap, global, argument, or unknown pointer
};

struct PtrOrigin {
  PtrKind kind = PtrKind::Bottom;
  int64_t slot_offset = 0;

  bool is_stack_derived() const {
    return kind == PtrKind::StackSlot || kind == PtrKind::StackAny;
  }

  bool operator==(const PtrOrigin& o) const {
    return kind == o.kind && (kind != PtrKind::StackSlot || slot_offset == o.slot_offset);
  }
};

using RegState = std::array<PtrOrigin, static_cast<size_t>(ir::Reg::Count)>;

struct EscapeResult {
  bool entire_frame_escaped = false;
  std::unordered_set<int64_t> escaped_slots;
  // Per-block, per-instruction incoming register state for precise base lookup.
  std::vector<std::vector<RegState>> inst_reg_states;

  bool is_slot_safe(int64_t offset) const {
    if (entire_frame_escaped) {
      return false;
    }
    return escaped_slots.find(offset) == escaped_slots.end();
  }
};

// Conservative fixed-point forward dataflow analysis over the CFG.
// Zero false positives: any unproven or potentially escaping stack slot is marked escaped.
EscapeResult analyze_stack_escapes(const ir::Function& fn);

} // namespace b0lt::tso
