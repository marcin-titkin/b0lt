#include "stack-escape-analyzer.hpp"

namespace b0lt::tso {

namespace {

constexpr size_t kRegCount = static_cast<size_t>(ir::Reg::Count);

size_t idx(ir::Reg r) {
  return static_cast<size_t>(r);
}

PtrOrigin join_origin(PtrOrigin a, PtrOrigin b) {
  if (a.kind == PtrKind::Bottom) return b;
  if (b.kind == PtrKind::Bottom) return a;
  if (a == b) return a;
  if (a.is_stack_derived() && b.is_stack_derived()) {
    return {PtrKind::StackAny, 0};
  }
  return {PtrKind::NonStack, 0};
}

bool join_state(RegState& dst, const RegState& src) {
  bool changed = false;
  for (size_t i = 0; i < kRegCount; ++i) {
    PtrOrigin merged = join_origin(dst[i], src[i]);
    if (!(merged == dst[i])) {
      dst[i] = merged;
      changed = true;
    }
  }
  return changed;
}

void mark_escaped(const PtrOrigin& origin, EscapeResult& result, bool& changed) {
  if (origin.kind == PtrKind::StackSlot) {
    if (result.escaped_slots.insert(origin.slot_offset).second) {
      changed = true;
    }
  } else if (origin.kind == PtrKind::StackAny) {
    if (!result.entire_frame_escaped) {
      result.entire_frame_escaped = true;
      changed = true;
    }
  }
}

RegState make_entry_state() {
  RegState s{};
  for (size_t i = 0; i < kRegCount; ++i) {
    s[i] = {PtrKind::NonStack, 0};
  }
  s[idx(ir::Reg::Rsp)] = {PtrKind::StackSlot, 0};
  s[idx(ir::Reg::Rbp)] = {PtrKind::StackSlot, 0};
  return s;
}

void transfer_inst(const ir::Instruction& inst, RegState& state,
                   EscapeResult& result, bool& escape_changed) {
  switch (inst.op) {
    case ir::Opcode::MovImm:
      state[idx(inst.dst)] = {PtrKind::NonStack, 0};
      break;
    case ir::Opcode::MovReg:
      state[idx(inst.dst)] = state[idx(inst.src1)];
      break;
    case ir::Opcode::LeaStack:
      state[idx(inst.dst)] = {PtrKind::StackSlot, inst.imm};
      break;
    case ir::Opcode::AddImm: {
      const auto base = state[idx(inst.src1)];
      if (base.kind == PtrKind::StackSlot) {
        state[idx(inst.dst)] = {PtrKind::StackSlot, base.slot_offset + inst.imm};
      } else if (base.kind == PtrKind::StackAny) {
        state[idx(inst.dst)] = {PtrKind::StackAny, 0};
      } else {
        state[idx(inst.dst)] = {PtrKind::NonStack, 0};
      }
      break;
    }
    case ir::Opcode::SubImm: {
      const auto base = state[idx(inst.src1)];
      if (base.kind == PtrKind::StackSlot) {
        state[idx(inst.dst)] = {PtrKind::StackSlot, base.slot_offset - inst.imm};
      } else if (base.kind == PtrKind::StackAny) {
        state[idx(inst.dst)] = {PtrKind::StackAny, 0};
      } else {
        state[idx(inst.dst)] = {PtrKind::NonStack, 0};
      }
      break;
    }
    case ir::Opcode::AddReg: {
      const auto a = state[idx(inst.src1)];
      const auto b = state[idx(inst.src2)];
      if (a.is_stack_derived() || b.is_stack_derived()) {
        state[idx(inst.dst)] = {PtrKind::StackAny, 0};
      } else {
        state[idx(inst.dst)] = {PtrKind::NonStack, 0};
      }
      break;
    }
    case ir::Opcode::MulReg:
    case ir::Opcode::XorReg:
    case ir::Opcode::SarImm:
    case ir::Opcode::CmovGe:
    case ir::Opcode::CmovAe:
    case ir::Opcode::Load64:
    case ir::Opcode::LoadReadOnly64:
    case ir::Opcode::MovF32Bits:
    case ir::Opcode::MovF32Reg:
    case ir::Opcode::LoadF32:
    case ir::Opcode::AddF32:
    case ir::Opcode::SubF32:
    case ir::Opcode::MulF32:
    case ir::Opcode::DivF32:
    case ir::Opcode::CvtI64ToF32:
    case ir::Opcode::CvtF32ToI64:
      // Conservative: values computed or loaded from memory are treated as NonStack.
      state[idx(inst.dst)] = {PtrKind::NonStack, 0};
      break;
    case ir::Opcode::Store64:
    case ir::Opcode::Store32:
    case ir::Opcode::Store8Indexed:
    case ir::Opcode::StoreF32: {
      // Storing a stack-derived pointer into memory escapes that stack slot!
      const auto val = state[idx(inst.src1)];
      if (val.is_stack_derived()) {
        mark_escaped(val, result, escape_changed);
      }
      break;
    }
    case ir::Opcode::CallExternal: {
      // Any stack-derived pointer in Windows/SysV argument registers escapes.
      constexpr ir::Reg kArgRegs[] = {
          ir::Reg::Rcx, ir::Reg::Rdx, ir::Reg::R8,
          ir::Reg::R9,  ir::Reg::Rdi, ir::Reg::Rsi};
      for (ir::Reg r : kArgRegs) {
        if (state[idx(r)].is_stack_derived()) {
          mark_escaped(state[idx(r)], result, escape_changed);
        }
      }
      // Return value from opaque external call is unknown.
      state[idx(ir::Reg::Rax)] = {PtrKind::NonStack, 0};
      break;
    }
    case ir::Opcode::Ret:
      if (state[idx(ir::Reg::Rax)].is_stack_derived()) {
        mark_escaped(state[idx(ir::Reg::Rax)], result, escape_changed);
      }
      break;
    case ir::Opcode::AtomicInc64:
    case ir::Opcode::FenceTso:
    case ir::Opcode::CmpReg:
    case ir::Opcode::CmpImm:
    case ir::Opcode::CmpF32:
    case ir::Opcode::TestReg:
    case ir::Opcode::BranchLt:
    case ir::Opcode::BranchEq:
    case ir::Opcode::BranchNe:
    case ir::Opcode::BranchLeU:
    case ir::Opcode::Jump:
      break;
  }
}

} // namespace

EscapeResult analyze_stack_escapes(const ir::Function& fn) {
  EscapeResult result;
  const size_t n = fn.blocks.size();
  if (n == 0) {
    return result;
  }

  std::vector<RegState> block_in(n);
  std::vector<RegState> block_out(n);
  result.inst_reg_states.resize(n);
  for (size_t i = 0; i < n; ++i) {
    result.inst_reg_states[i].resize(fn.blocks[i].instructions.size());
  }

  block_in[0] = make_entry_state();

  bool changed = true;
  while (changed) {
    changed = false;
    for (size_t b = 0; b < n; ++b) {
      if (b > 0) {
        for (int32_t pred : fn.blocks[b].predecessors) {
          if (join_state(block_in[b], block_out[pred])) {
            changed = true;
          }
        }
      }

      RegState cur = block_in[b];
      const auto& insts = fn.blocks[b].instructions;
      for (size_t i = 0; i < insts.size(); ++i) {
        result.inst_reg_states[b][i] = cur;
        transfer_inst(insts[i], cur, result, changed);
      }

      if (join_state(block_out[b], cur)) {
        changed = true;
      }
    }
  }

  return result;
}

} // namespace b0lt::tso
