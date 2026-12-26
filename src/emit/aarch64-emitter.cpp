#include "aarch64-emitter.hpp"

#include <sstream>

namespace b0lt::emit {

namespace {

const char* map_reg(ir::Reg r) {
  switch (r) {
    case ir::Reg::Rdi: return "x0";
    case ir::Reg::Rsi: return "x1";
    case ir::Reg::Rdx: return "x2";
    case ir::Reg::Rcx: return "x3";
    case ir::Reg::R8:  return "x4";
    case ir::Reg::R9:  return "x5";
    case ir::Reg::R10: return "x6";
    case ir::Reg::R11: return "x7";
    case ir::Reg::Rax: return "x9";
    case ir::Reg::Rbx: return "x10";
    case ir::Reg::Rsp: return "sp";
    case ir::Reg::Rbp: return "x29";
    default:           return "x9";
  }
}

uint32_t align16(uint32_t bytes) {
  return (bytes + 15u) & ~15u;
}

bool should_emit_tso(const ir::Instruction& inst, EmitMode mode) {
  switch (mode) {
    case EmitMode::FullTso:
      return true;
    case EmitMode::UnsafeNoTso:
      return false;
    case EmitMode::SafeRelaxedTso:
      return inst.tso_policy == ir::TsoPolicy::RequireTso;
  }
  return true;
}

std::string block_label(const std::string& sym, int32_t id) {
  return ".L" + sym + "_bb" + std::to_string(id);
}

void emit_addr_in_x11(std::ostringstream& out, ir::Reg base, int64_t imm) {
  if (imm == 0) {
    out << "  mov x11, " << map_reg(base) << "\n";
  } else if (imm > 0) {
    out << "  add x11, " << map_reg(base) << ", #" << imm << "\n";
  } else {
    out << "  sub x11, " << map_reg(base) << ", #" << (-imm) << "\n";
  }
}

} // namespace

EmitResult emit_aarch64_function(const ir::Function& fn,
                                 const std::string& symbol_name,
                                 EmitMode mode) {
  EmitResult res;
  std::ostringstream out;
  const uint32_t frame = align16(fn.stack_frame_bytes);

  out << ".text\n";
  out << ".p2align 4\n";
  out << ".global " << symbol_name << "\n";
  out << ".type " << symbol_name << ", %function\n";
  out << symbol_name << ":\n";
  if (frame > 0) {
    out << "  sub sp, sp, #" << frame << "\n";
  }

  for (const auto& bb : fn.blocks) {
    out << block_label(symbol_name, bb.id) << ":\n";
    for (const auto& inst : bb.instructions) {
      switch (inst.op) {
        case ir::Opcode::MovImm:
          out << "  mov " << map_reg(inst.dst) << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::MovReg:
          out << "  mov " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << "\n";
          break;
        case ir::Opcode::LeaStack:
          out << "  add " << map_reg(inst.dst) << ", sp, #" << inst.imm << "\n";
          break;
        case ir::Opcode::AddReg:
          out << "  add " << map_reg(inst.dst) << ", " << map_reg(inst.src1)
              << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::AddImm:
          out << "  add " << map_reg(inst.dst) << ", " << map_reg(inst.src1)
              << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::SubImm:
          out << "  subs " << map_reg(inst.dst) << ", " << map_reg(inst.src1)
              << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::MulReg:
          out << "  mul " << map_reg(inst.dst) << ", " << map_reg(inst.src1)
              << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::XorReg:
          out << "  eor " << map_reg(inst.dst) << ", " << map_reg(inst.src1)
              << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::Load64:
        case ir::Opcode::LoadReadOnly64: {
          if (should_emit_tso(inst, mode)) {
            out << "  ldapur " << map_reg(inst.dst) << ", [" << map_reg(inst.src1)
                << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  ldr " << map_reg(inst.dst) << ", [" << map_reg(inst.src1)
                << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        }
        case ir::Opcode::Store64: {
          if (should_emit_tso(inst, mode)) {
            out << "  stlur " << map_reg(inst.src1) << ", [" << map_reg(inst.dst)
                << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  str " << map_reg(inst.src1) << ", [" << map_reg(inst.dst)
                << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        }
        case ir::Opcode::AtomicInc64:
          emit_addr_in_x11(out, inst.dst, inst.imm);
          out << "  mov x12, #1\n";
          out << "  ldaddal x12, xzr, [x11]\n";
          ++res.stats.atomic_insts;
          break;
        case ir::Opcode::FenceTso:
          if (mode != EmitMode::UnsafeNoTso) {
            out << "  dmb ish\n";
          }
          break;
        case ir::Opcode::CmpReg:
          out << "  cmp " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::TestReg:
          out << "  tst " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::BranchLt:
          out << "  b.lt " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::BranchEq:
          out << "  b.eq " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::BranchNe:
          out << "  b.ne " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::Jump:
          out << "  b " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::CallExternal:
          out << "  nop // opaque external call placeholder\n";
          break;
        case ir::Opcode::Ret:
          out << "  mov x0, " << map_reg(ir::Reg::Rax) << "\n";
          if (frame > 0) {
            out << "  add sp, sp, #" << frame << "\n";
          }
          out << "  ret\n";
          break;
      }
    }
  }

  out << ".size " << symbol_name << ", .-" << symbol_name << "\n";
  res.assembly = out.str();
  return res;
}

} // namespace b0lt::emit
