#include "tso-elision-pass.hpp"

#include "../ir/cfg-builder.hpp"

namespace b0lt::tso {

TsoElisionStats run_safe_tso_elision(ir::Function& fn) {
  ir::build_cfg(fn);
  const EscapeResult escape = analyze_stack_escapes(fn);

  TsoElisionStats stats{};
  stats.entire_frame_escaped = escape.entire_frame_escaped;

  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    auto& insts = fn.blocks[b].instructions;
    for (size_t i = 0; i < insts.size(); ++i) {
      auto& inst = insts[i];
      if (!inst.is_memory_access()) {
        continue;
      }

      ++stats.total_mem_ops;

      if (inst.op == ir::Opcode::AtomicInc64) {
        inst.mem_space = ir::MemSpace::Shared;
        inst.tso_policy = ir::TsoPolicy::RequireTso;
        ++stats.kept_atomic;
        continue;
      }

      if (inst.op == ir::Opcode::LoadReadOnly64) {
        inst.mem_space = ir::MemSpace::ReadOnly;
        inst.tso_policy = ir::TsoPolicy::Relaxed;
        ++stats.relaxed_readonly;
        continue;
      }

      // Loads use src1 as base; Stores use dst as base.
      const bool is_load = (inst.op == ir::Opcode::Load64 || inst.op == ir::Opcode::LoadF32);
      const ir::Reg base_reg = is_load ? inst.src1 : inst.dst;
      const auto& reg_state = escape.inst_reg_states[b][i];
      const PtrOrigin base = reg_state[static_cast<size_t>(base_reg)];

      if (base.kind == PtrKind::StackSlot) {
        const int64_t effective_offset = base.slot_offset + inst.imm;
        if (escape.is_slot_safe(effective_offset)) {
          inst.mem_space = ir::MemSpace::StackLocal;
          inst.tso_policy = ir::TsoPolicy::Relaxed;
          ++stats.relaxed_stack_local;
          continue;
        }
      } else if (base.kind == PtrKind::StackAny && !escape.entire_frame_escaped &&
                 escape.escaped_slots.empty()) {
        // Dynamic index into stack array is safe ONLY when zero slots in the frame escaped.
        inst.mem_space = ir::MemSpace::StackLocal;
        inst.tso_policy = ir::TsoPolicy::Relaxed;
        ++stats.relaxed_stack_local;
        continue;
      }

      // Conservative default: keep full x86-TSO ordering.
      inst.mem_space = ir::MemSpace::Shared;
      inst.tso_policy = ir::TsoPolicy::RequireTso;
      ++stats.kept_shared_or_escaped;
    }
  }

  return stats;
}

} // namespace b0lt::tso
