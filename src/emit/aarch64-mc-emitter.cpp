#include "aarch64-mc-emitter.hpp"

#include <cstring>

namespace b0lt::emit {

namespace {

uint32_t enc_reg(ir::Reg r) {
  switch (r) {
    case ir::Reg::Rdi: return 0;  // x0
    case ir::Reg::Rsi: return 1;  // x1
    case ir::Reg::Rdx: return 2;  // x2
    case ir::Reg::Rcx: return 3;  // x3
    case ir::Reg::R8:  return 4;  // x4
    case ir::Reg::R9:  return 5;  // x5
    case ir::Reg::R10: return 6;  // x6
    case ir::Reg::R11: return 7;  // x7
    case ir::Reg::Rax: return 9;  // x9
    case ir::Reg::Rbx: return 10; // x10
    case ir::Reg::R12: return 13; // x13
    case ir::Reg::R13: return 14; // x14
    case ir::Reg::R14: return 15; // x15
    case ir::Reg::Rsp: return 31; // sp
    case ir::Reg::Rbp: return 29; // x29
    default:           return 9;
  }
}

uint32_t align16(uint32_t b) { return (b + 15u) & ~15u; }

bool use_tso(const ir::Instruction& inst, EmitMode mode) {
  if (mode == EmitMode::FullTso) return true;
  if (mode == EmitMode::UnsafeNoTso) return false;
  return inst.tso_policy == ir::TsoPolicy::RequireTso;
}

uint32_t enc_add_imm(uint32_t rd, uint32_t rn, uint32_t imm12) {
  return 0x91000000u | ((imm12 & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rd & 31u);
}

uint32_t enc_sub_imm(uint32_t rd, uint32_t rn, uint32_t imm12, bool set_flags) {
  const uint32_t base = set_flags ? 0xF1000000u : 0xD1000000u;
  return base | ((imm12 & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rd & 31u);
}

uint32_t enc_movz64(uint32_t rd, uint32_t imm16) {
  return 0xD2800000u | ((imm16 & 0xFFFFu) << 5) | (rd & 31u);
}

uint32_t enc_mov_reg(uint32_t rd, uint32_t rm) {
  return 0xAA0003E0u | ((rm & 31u) << 16) | (rd & 31u);
}

uint32_t enc_add_reg(uint32_t rd, uint32_t rn, uint32_t rm) {
  return 0x8B000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u);
}

uint32_t enc_eor_reg(uint32_t rd, uint32_t rn, uint32_t rm) {
  return 0xCA000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u);
}

uint32_t enc_tst_reg(uint32_t rn, uint32_t rm) {
  return 0xEA00001Fu | ((rm & 31u) << 16) | ((rn & 31u) << 5);
}

uint32_t enc_cmp_reg(uint32_t rn, uint32_t rm) {
  return 0xEB00001Fu | ((rm & 31u) << 16) | ((rn & 31u) << 5);
}

uint32_t enc_ldr64(uint32_t rt, uint32_t rn, uint32_t uimm_bytes) {
  return 0xF9400000u | (((uimm_bytes / 8u) & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rt & 31u);
}

uint32_t enc_str64(uint32_t rt, uint32_t rn, uint32_t uimm_bytes) {
  return 0xF9000000u | (((uimm_bytes / 8u) & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rt & 31u);
}

// ARMv8.4 FEAT_LRCPC2 unscaled load-acquire PC / store-release (9-bit signed byte offset)
uint32_t enc_ldapur64(uint32_t rt, uint32_t rn, int32_t simm9) {
  return 0xD9400000u | ((static_cast<uint32_t>(simm9) & 0x1FFu) << 12) |
         ((rn & 31u) << 5) | (rt & 31u);
}

uint32_t enc_stlur64(uint32_t rt, uint32_t rn, int32_t simm9) {
  return 0xD9000000u | ((static_cast<uint32_t>(simm9) & 0x1FFu) << 12) |
         ((rn & 31u) << 5) | (rt & 31u);
}

struct BranchFixup {
  size_t word_index = 0;
  int32_t target_bb = 0;
  bool is_uncond = false;
  uint32_t cond = 0;
};

} // namespace

std::vector<uint8_t> MachineCodeResult::to_bytes() const {
  std::vector<uint8_t> out(words.size() * 4);
  if (!words.empty()) {
    std::memcpy(out.data(), words.data(), out.size());
  }
  return out;
}

MachineCodeResult emit_aarch64_machine_code(const ir::Function& fn, EmitMode mode) {
  MachineCodeResult res;
  const uint32_t frame = align16(fn.stack_frame_bytes);
  if (frame > 0) {
    res.words.push_back(enc_sub_imm(31, 31, frame, false)); // sub sp, sp, #frame
  }

  std::vector<size_t> bb_offsets(fn.blocks.size(), 0);
  std::vector<BranchFixup> fixups;

  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    bb_offsets[b] = res.words.size();
    for (const auto& inst : fn.blocks[b].instructions) {
      switch (inst.op) {
        case ir::Opcode::MovImm:
          res.words.push_back(enc_movz64(enc_reg(inst.dst), static_cast<uint32_t>(inst.imm)));
          break;
        case ir::Opcode::MovReg:
          res.words.push_back(enc_mov_reg(enc_reg(inst.dst), enc_reg(inst.src1)));
          break;
        case ir::Opcode::AddReg:
          res.words.push_back(enc_add_reg(enc_reg(inst.dst), enc_reg(inst.src1), enc_reg(inst.src2)));
          break;
        case ir::Opcode::AddImm:
          res.words.push_back(enc_add_imm(enc_reg(inst.dst), enc_reg(inst.src1),
                                          static_cast<uint32_t>(inst.imm)));
          break;
        case ir::Opcode::SubImm:
          res.words.push_back(enc_sub_imm(enc_reg(inst.dst), enc_reg(inst.src1),
                                          static_cast<uint32_t>(inst.imm), true));
          break;
        case ir::Opcode::XorReg:
          res.words.push_back(enc_eor_reg(enc_reg(inst.dst), enc_reg(inst.src1), enc_reg(inst.src2)));
          break;
        case ir::Opcode::Load64:
        case ir::Opcode::LoadReadOnly64:
          if (use_tso(inst, mode)) {
            res.words.push_back(enc_ldapur64(enc_reg(inst.dst), enc_reg(inst.src1),
                                             static_cast<int32_t>(inst.imm)));
            ++res.stats.tso_mem_insts;
          } else {
            res.words.push_back(enc_ldr64(enc_reg(inst.dst), enc_reg(inst.src1),
                                          static_cast<uint32_t>(inst.imm)));
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::Store64:
          if (use_tso(inst, mode)) {
            res.words.push_back(enc_stlur64(enc_reg(inst.src1), enc_reg(inst.dst),
                                            static_cast<int32_t>(inst.imm)));
            ++res.stats.tso_mem_insts;
          } else {
            res.words.push_back(enc_str64(enc_reg(inst.src1), enc_reg(inst.dst),
                                          static_cast<uint32_t>(inst.imm)));
            ++res.stats.relaxed_mem_insts;
          }
          break;
        case ir::Opcode::CmpReg:
          res.words.push_back(enc_cmp_reg(enc_reg(inst.src1), enc_reg(inst.src2)));
          break;
        case ir::Opcode::TestReg:
          res.words.push_back(enc_tst_reg(enc_reg(inst.src1), enc_reg(inst.src2)));
          break;
        case ir::Opcode::BranchEq:
        case ir::Opcode::BranchNe:
        case ir::Opcode::BranchLt:
        case ir::Opcode::BranchLeU: {
          const uint32_t cond = (inst.op == ir::Opcode::BranchEq) ? 0x0u
                              : (inst.op == ir::Opcode::BranchNe) ? 0x1u
                              : (inst.op == ir::Opcode::BranchLt) ? 0xBu
                                                                  : 0x9u;
          fixups.push_back({res.words.size(), inst.target_block, false, cond});
          res.words.push_back(0x54000000u | cond);
          break;
        }
        case ir::Opcode::Jump:
          fixups.push_back({res.words.size(), inst.target_block, true, 0});
          res.words.push_back(0x14000000u);
          break;
        case ir::Opcode::Ret:
          res.words.push_back(enc_mov_reg(0, enc_reg(ir::Reg::Rax))); // mov x0, x9
          if (frame > 0) {
            res.words.push_back(enc_add_imm(31, 31, frame)); // add sp, sp, #frame
          }
          res.words.push_back(0xD65F03C0u); // ret
          break;
        default:
          res.error = "Unsupported IR opcode in direct binary emitter";
          return res;
      }
    }
  }

  for (const auto& fx : fixups) {
    if (fx.target_bb < 0 || static_cast<size_t>(fx.target_bb) >= bb_offsets.size()) {
      res.error = "Invalid branch target block in binary emitter";
      return res;
    }
    const int64_t rel =
        static_cast<int64_t>(bb_offsets[fx.target_bb]) - static_cast<int64_t>(fx.word_index);
    if (fx.is_uncond) {
      res.words[fx.word_index] = 0x14000000u | (static_cast<uint32_t>(rel) & 0x03FFFFFFu);
    } else {
      res.words[fx.word_index] =
          0x54000000u | ((static_cast<uint32_t>(rel) & 0x7FFFFu) << 5) | fx.cond;
    }
  }

  res.ok = true;
  return res;
}

} // namespace b0lt::emit
