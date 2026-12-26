#include "aarch64-emitter.hpp"

#include <sstream>

namespace b0lt::emit {

namespace {

const char* map_reg(ir::Reg r) {
  switch (r) {
    case ir::Reg::Rdi:  return "x0";
    case ir::Reg::Rsi:  return "x1";
    case ir::Reg::Rdx:  return "x2";
    case ir::Reg::Rcx:  return "x3";
    case ir::Reg::R8:   return "x4";
    case ir::Reg::R9:   return "x5";
    case ir::Reg::R10:  return "x6";
    case ir::Reg::R11:  return "x7";
    case ir::Reg::Rax:  return "x9";
    case ir::Reg::Rbx:  return "x10";
    case ir::Reg::R12:  return "x13";
    case ir::Reg::R13:  return "x14";
    case ir::Reg::R14:  return "x15";
    case ir::Reg::R15:  return "x19";
    case ir::Reg::Rsp:  return "sp";
    case ir::Reg::Rbp:  return "x29";
    case ir::Reg::Xmm0: return "s0";
    case ir::Reg::Xmm1: return "s1";
    case ir::Reg::Xmm2: return "s2";
    case ir::Reg::Xmm3: return "s3";
    case ir::Reg::Xmm4: return "s4";
    case ir::Reg::Xmm5: return "s5";
    case ir::Reg::Xmm6: return "s6";
    case ir::Reg::Xmm7: return "s7";
    case ir::Reg::Xmm8:   return "s8";
    case ir::Reg::XmmTmp: return "s16";
    default:            return "x9";
  }
}

const char* map_wreg(ir::Reg r) {
  switch (r) {
    case ir::Reg::Rdi: return "w0";
    case ir::Reg::Rsi: return "w1";
    case ir::Reg::Rdx: return "w2";
    case ir::Reg::Rcx: return "w3";
    case ir::Reg::R8:  return "w4";
    case ir::Reg::R9:  return "w5";
    case ir::Reg::R10: return "w6";
    case ir::Reg::R11: return "w7";
    case ir::Reg::Rax: return "w9";
    case ir::Reg::Rbx: return "w10";
    case ir::Reg::R12: return "w13";
    case ir::Reg::R13: return "w14";
    case ir::Reg::R14: return "w15";
    case ir::Reg::R15: return "w19";
    default:           return "w9";
  }
}

uint32_t align16(uint32_t bytes) {
  return (bytes + 15u) & ~15u;
}

bool should_emit_tso(const ir::Instruction& inst, EmitMode mode) {
  switch (mode) {
    case EmitMode::FullTso: return true;
    case EmitMode::UnsafeNoTso: return false;
    case EmitMode::SafeRelaxedTso: return inst.tso_policy == ir::TsoPolicy::RequireTso;
  }
  return true;
}

std::string block_label(const std::string& sym, int32_t id) {
  return ".L" + sym + "_bb" + std::to_string(id);
}

void emit_mov_u32_in_w12(std::ostringstream& out, uint32_t v) {
  out << "  movz w12, #" << (v & 0xFFFFu) << "\n";
  if ((v >> 16) != 0) {
    out << "  movk w12, #" << ((v >> 16) & 0xFFFFu) << ", lsl #16\n";
  }
}

void emit_addr_in_x11(std::ostringstream& out, ir::Reg base, int64_t imm) {
  if (imm == 0) out << "  mov x11, " << map_reg(base) << "\n";
  else if (imm > 0) out << "  add x11, " << map_reg(base) << ", #" << imm << "\n";
  else out << "  sub x11, " << map_reg(base) << ", #" << (-imm) << "\n";
}

} // namespace

EmitResult emit_aarch64_function(const ir::Function& fn,
                                 const std::string& symbol_name,
                                 EmitMode mode) {
  EmitResult res;
  std::ostringstream out;
  // Reserve extra 16B at top of frame to save/restore callee-saved d8 (AAPCS64).
  const uint32_t frame = align16(fn.stack_frame_bytes) + 16u;
  const uint32_t d8_slot = frame - 16u;

  out << ".text\n.p2align 4\n.global " << symbol_name << "\n.type " << symbol_name
      << ", %function\n" << symbol_name << ":\n";
  out << "  sub sp, sp, #" << frame << "\n";
  out << "  str d8, [sp, #" << d8_slot << "]\n";

  for (const auto& bb : fn.blocks) {
    out << block_label(symbol_name, bb.id) << ":\n";
    for (const auto& inst : bb.instructions) {
      switch (inst.op) {
        case ir::Opcode::MovImm: {
          const uint64_t u = static_cast<uint64_t>(inst.imm);
          if (u <= 0xFFFFull) {
            out << "  mov " << map_reg(inst.dst) << ", #" << u << "\n";
          } else {
            emit_mov_u32_in_w12(out, static_cast<uint32_t>(u));
            out << "  mov " << map_wreg(inst.dst) << ", w12\n";
          }
          break;
        }
        case ir::Opcode::MovReg:
          out << "  mov " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << "\n";
          break;
        case ir::Opcode::LeaStack:
          out << "  add " << map_reg(inst.dst) << ", sp, #" << inst.imm << "\n";
          break;
        case ir::Opcode::AddReg:
          out << "  add " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::AddImm:
          out << "  add " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::SubImm:
          out << "  subs " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::MulReg:
          out << "  mul " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::XorReg:
          out << "  eor " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::SarImm:
          out << "  asr " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", #" << inst.imm << "\n";
          break;
        case ir::Opcode::CmovGe:
          out << "  csel " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.dst) << ", ge\n";
          break;
        case ir::Opcode::CmovAe:
          out << "  csel " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.dst) << ", hs\n";
          break;
        case ir::Opcode::Load64:
        case ir::Opcode::LoadReadOnly64:
          if (should_emit_tso(inst, mode)) {
            out << "  ldapur " << map_reg(inst.dst) << ", [" << map_reg(inst.src1) << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  ldr " << map_reg(inst.dst) << ", [" << map_reg(inst.src1) << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::Store64:
          if (should_emit_tso(inst, mode)) {
            out << "  stlur " << map_reg(inst.src1) << ", [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  str " << map_reg(inst.src1) << ", [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::Store32:
          if (should_emit_tso(inst, mode)) {
            out << "  stlur " << map_wreg(inst.src1) << ", [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  str " << map_wreg(inst.src1) << ", [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::Store8Indexed:
          out << "  add x11, " << map_reg(inst.dst) << ", " << map_reg(inst.src2) << "\n";
          if (should_emit_tso(inst, mode)) {
            out << "  stlurb " << map_wreg(inst.src1) << ", [x11, #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  strb " << map_wreg(inst.src1) << ", [x11, #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::MovF32Bits:
          if (inst.imm == 0) {
            out << "  fmov " << map_reg(inst.dst) << ", wzr\n";
          } else {
            emit_mov_u32_in_w12(out, static_cast<uint32_t>(inst.imm));
            out << "  fmov " << map_reg(inst.dst) << ", w12\n";
          }
          break;
        case ir::Opcode::MovF32Reg:
          out << "  fmov " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << "\n";
          break;
        case ir::Opcode::LoadF32:
          if (should_emit_tso(inst, mode)) {
            out << "  ldapur w12, [" << map_reg(inst.src1) << ", #" << inst.imm << "]\n";
            out << "  fmov " << map_reg(inst.dst) << ", w12\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  ldr " << map_reg(inst.dst) << ", [" << map_reg(inst.src1) << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::StoreF32:
          if (should_emit_tso(inst, mode)) {
            out << "  fmov w12, " << map_reg(inst.src1) << "\n";
            out << "  stlur w12, [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.tso_mem_insts;
          } else {
            out << "  str " << map_reg(inst.src1) << ", [" << map_reg(inst.dst) << ", #" << inst.imm << "]\n";
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::AddF32:
          out << "  fadd " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::SubF32:
          out << "  fsub " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::MulF32:
          out << "  fmul " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::DivF32:
          out << "  fdiv " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::CvtI64ToF32:
          out << "  scvtf " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << "\n";
          break;
        case ir::Opcode::CvtF32ToI64:
          out << "  fcvtzs " << map_reg(inst.dst) << ", " << map_reg(inst.src1) << "\n";
          break;
        case ir::Opcode::CmpF32:
          out << "  fcmp " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::AtomicInc64:
          emit_addr_in_x11(out, inst.dst, inst.imm);
          out << "  mov x12, #1\n  ldaddal x12, xzr, [x11]\n";
          ++res.stats.atomic_insts;
          break;
        case ir::Opcode::FenceTso:
          if (mode != EmitMode::UnsafeNoTso) out << "  dmb ish\n";
          break;
        case ir::Opcode::CmpReg:
          out << "  cmp " << map_reg(inst.src1) << ", " << map_reg(inst.src2) << "\n";
          break;
        case ir::Opcode::CmpImm:
          out << "  cmp " << map_reg(inst.src1) << ", #" << inst.imm << "\n";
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
        case ir::Opcode::BranchLeU:
          out << "  b.ls " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::Jump:
          out << "  b " << block_label(symbol_name, inst.target_block) << "\n";
          break;
        case ir::Opcode::CallExternal:
          out << "  nop // opaque external call\n";
          break;
        case ir::Opcode::Ret:
          out << "  mov x0, " << map_reg(ir::Reg::Rax) << "\n";
          out << "  ldr d8, [sp, #" << d8_slot << "]\n";
          out << "  add sp, sp, #" << frame << "\n";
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
