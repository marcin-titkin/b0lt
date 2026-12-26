#include "x86-64-decoder.hpp"

#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace b0lt::decode {

namespace {

ir::Reg map_x86_reg(uint8_t num) {
  return static_cast<ir::Reg>(num & 0xF);
}

ir::Reg map_xmm_reg(uint8_t num) {
  return static_cast<ir::Reg>(static_cast<uint8_t>(ir::Reg::Xmm0) + (num & 0xF));
}

struct ModRmMem {
  bool is_mem = false;
  bool is_rip_rel = false;
  bool has_index = false;
  ir::Reg base = ir::Reg::Rax;
  ir::Reg index = ir::Reg::Rax;
  int64_t disp = 0;
  uint8_t reg_field = 0;
  uint8_t rm_field = 0;
};

struct DecodedInst {
  uint32_t rva = 0;
  uint32_t target_rva = 0;
  bool has_branch_target = false;
  std::vector<ir::Instruction> ir_ops;
};

bool read_i32(const uint8_t* data, size_t len, size_t& pos, int32_t& out) {
  if (pos + 4 > len) return false;
  std::memcpy(&out, data + pos, 4);
  pos += 4;
  return true;
}

bool decode_modrm(const uint8_t* data, size_t len, size_t& pos,
                  uint8_t rex_r, uint8_t rex_x, uint8_t rex_b, ModRmMem& out) {
  if (pos >= len) return false;
  const uint8_t modrm = data[pos++];
  const uint8_t mod = (modrm >> 6) & 3;
  out.reg_field = static_cast<uint8_t>(((modrm >> 3) & 7) | (rex_r << 3));
  out.rm_field = static_cast<uint8_t>((modrm & 7) | (rex_b << 3));

  if (mod == 3) {
    out.is_mem = false;
    return true;
  }

  out.is_mem = true;
  if ((modrm & 7) == 4) {
    if (pos >= len) return false;
    const uint8_t sib = data[pos++];
    out.base = map_x86_reg(static_cast<uint8_t>((sib & 7) | (rex_b << 3)));
    const uint8_t idx_num = static_cast<uint8_t>(((sib >> 3) & 7) | (rex_x << 3));
    if (idx_num != 4) { // 4 = RSP means no index register in SIB
      out.has_index = true;
      out.index = map_x86_reg(idx_num);
    }
  } else if (mod == 0 && (modrm & 7) == 5) {
    out.is_rip_rel = true;
    int32_t d = 0;
    if (!read_i32(data, len, pos, d)) return false;
    out.disp = d;
    return true;
  } else {
    out.base = map_x86_reg(out.rm_field);
  }

  if (mod == 1) {
    if (pos >= len) return false;
    out.disp = static_cast<int8_t>(data[pos++]);
  } else if (mod == 2) {
    int32_t d = 0;
    if (!read_i32(data, len, pos, d)) return false;
    out.disp = d;
  }
  return true;
}

bool read_rdata_u32(const pe::PeImage& image, uint32_t rva, uint32_t& out) {
  const auto off = image.rva_to_file_offset(rva);
  if (!off.has_value() || *off + 4 > image.raw_bytes.size()) return false;
  std::memcpy(&out, image.raw_bytes.data() + *off, 4);
  return true;
}

} // namespace

DecodeResult decode_pe64_function(const pe::PeImage& image,
                                  const std::string& fn_name,
                                  uint32_t start_rva,
                                  uint32_t max_bytes) {
  DecodeResult res;
  res.function.name = fn_name;
  const uint32_t entry_rva = (start_rva != 0) ? start_rva : image.entry_point_rva;
  const auto file_off = image.rva_to_file_offset(entry_rva);
  if (!file_off.has_value()) {
    res.error = "Start RVA not mapped in PE sections";
    return res;
  }

  const auto* sec = image.find_section_by_rva(entry_rva);
  const uint32_t avail = std::min<uint32_t>(
      max_bytes, sec->raw_size - (entry_rva - sec->virtual_address));
  const uint8_t* code = image.raw_bytes.data() + *file_off;

  std::vector<DecodedInst> decoded;
  std::set<uint32_t> block_starts;
  block_starts.insert(entry_rva);

  size_t pos = 0;
  uint32_t stack_frame = 0;
  while (pos < avail) {
    const uint32_t inst_rva = entry_rva + static_cast<uint32_t>(pos);
    bool has_lock = false;
    bool has_f3 = false;
    uint8_t rex_w = 0, rex_r = 0, rex_x = 0, rex_b = 0;

    while (pos < avail && (code[pos] == 0x66 || code[pos] == 0x2E ||
                           code[pos] == 0xF0 || code[pos] == 0xF3)) {
      if (code[pos] == 0xF0) has_lock = true;
      if (code[pos] == 0xF3) has_f3 = true;
      ++pos;
    }
    if (pos >= avail) break;

    if ((code[pos] & 0xF0) == 0x40) {
      const uint8_t rex = code[pos++];
      rex_w = (rex >> 3) & 1;
      rex_r = (rex >> 2) & 1;
      rex_x = (rex >> 1) & 1;
      rex_b = rex & 1;
      if (pos >= avail) break;
    }

    const uint8_t op = code[pos++];
    DecodedInst di;
    di.rva = inst_rva;

    if (op == 0x90 || (op >= 0x50 && op <= 0x5F)) {
      // NOP or prologue/epilogue PUSH/POP (callee-saved handled by emitter)
    } else if (op == 0xC3) {
      di.ir_ops.push_back({ir::Opcode::Ret});
      decoded.push_back(di);
      bool has_forward = false;
      const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);
      for (uint32_t t : block_starts) {
        if (t >= next_rva) { has_forward = true; break; }
      }
      if (!has_forward) break;
      block_starts.insert(next_rva);
      continue;
    } else if (op == 0x0F) {
      if (pos >= avail) { res.error = "Truncated 0F"; return res; }
      const uint8_t op2 = code[pos++];
      if (op2 == 0x1F) {
        ModRmMem m;
        if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated 0F 1F"; return res; }
      } else if (op2 == 0x84 || op2 == 0x85 || op2 == 0x86 || op2 == 0x8C) {
        int32_t rel = 0;
        if (!read_i32(code, avail, pos, rel)) { res.error = "Truncated Jcc rel32"; return res; }
        const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);
        di.target_rva = static_cast<uint32_t>(static_cast<int64_t>(next_rva) + rel);
        di.has_branch_target = true;
        block_starts.insert(di.target_rva);
        block_starts.insert(next_rva);
        const ir::Opcode br = (op2 == 0x84) ? ir::Opcode::BranchEq
                            : (op2 == 0x85) ? ir::Opcode::BranchNe
                            : (op2 == 0x86) ? ir::Opcode::BranchLeU
                                            : ir::Opcode::BranchLt;
        di.ir_ops.push_back({br});
      } else {
        ModRmMem m;
        if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated 0F ModRM"; return res; }
        const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);
        const ir::Reg xr = map_xmm_reg(m.reg_field);
        const ir::Reg xrm = map_xmm_reg(m.rm_field);

        if (op2 == 0x4D || op2 == 0x43) {
          di.ir_ops.push_back({op2 == 0x4D ? ir::Opcode::CmovGe : ir::Opcode::CmovAe,
                               map_x86_reg(m.reg_field), map_x86_reg(m.rm_field)});
        } else if (op2 == 0x57 && !m.is_mem && m.reg_field == m.rm_field) {
          di.ir_ops.push_back({ir::Opcode::MovF32Bits, xr, xr, xr, 0});
        } else if (op2 == 0x28 || op2 == 0x29) {
          if (!m.is_mem) di.ir_ops.push_back({ir::Opcode::MovF32Reg, xr, xrm});
          // Memory movaps [rsp+disp], xmm6..8 is MSVC prologue/epilogue save/restore (skipped).
        } else if (op2 == 0x2E) {
          // ucomiss xmm, reg/mem
          if (m.is_mem) {
            di.ir_ops.push_back({ir::Opcode::LoadF32, ir::Reg::XmmTmp, m.base, ir::Reg::Rax, m.disp});
            di.ir_ops.push_back({ir::Opcode::CmpF32, ir::Reg::Rax, xr, ir::Reg::XmmTmp});
          } else {
            di.ir_ops.push_back({ir::Opcode::CmpF32, ir::Reg::Rax, xr, xrm});
          }
        } else if (has_f3 && op2 == 0x10) {
          if (m.is_mem && m.is_rip_rel) {
            const uint32_t target = static_cast<uint32_t>(static_cast<int64_t>(next_rva) + m.disp);
            uint32_t bits = 0;
            if (!read_rdata_u32(image, target, bits)) { res.error = "Bad .rdata float RVA"; return res; }
            di.ir_ops.push_back({ir::Opcode::MovF32Bits, xr, xr, xr, bits});
          } else if (m.is_mem) {
            di.ir_ops.push_back({ir::Opcode::LoadF32, xr, m.base, ir::Reg::Rax, m.disp});
          } else {
            di.ir_ops.push_back({ir::Opcode::MovF32Reg, xr, xrm});
          }
        } else if (has_f3 && op2 == 0x11 && m.is_mem) {
          di.ir_ops.push_back({ir::Opcode::StoreF32, m.base, xr, ir::Reg::Rax, m.disp});
        } else if (has_f3 && (op2 == 0x58 || op2 == 0x5C || op2 == 0x59 || op2 == 0x5E)) {
          const ir::Opcode fop = (op2 == 0x58) ? ir::Opcode::AddF32
                               : (op2 == 0x5C) ? ir::Opcode::SubF32
                               : (op2 == 0x59) ? ir::Opcode::MulF32
                                               : ir::Opcode::DivF32;
          if (m.is_mem) {
            di.ir_ops.push_back({ir::Opcode::LoadF32, ir::Reg::XmmTmp, m.base, ir::Reg::Rax, m.disp});
            di.ir_ops.push_back({fop, xr, xr, ir::Reg::XmmTmp});
          } else {
            di.ir_ops.push_back({fop, xr, xr, xrm});
          }
        } else if (has_f3 && op2 == 0x2A && !m.is_mem) {
          di.ir_ops.push_back({ir::Opcode::CvtI64ToF32, xr, map_x86_reg(m.rm_field)});
        } else if (has_f3 && op2 == 0x2C && !m.is_mem) {
          di.ir_ops.push_back({ir::Opcode::CvtF32ToI64, map_x86_reg(m.reg_field), xrm});
        } else {
          res.error = "Unsupported 0F opcode: 0x" + std::to_string(op2);
          return res;
        }
      }
    } else if (op >= 0xB8 && op <= 0xBF) {
      const ir::Reg dst = map_x86_reg(static_cast<uint8_t>((op - 0xB8) | (rex_b << 3)));
      if (rex_w) {
        if (pos + 8 > avail) { res.error = "Truncated mov imm64"; return res; }
        int64_t imm = 0; std::memcpy(&imm, code + pos, 8); pos += 8;
        di.ir_ops.push_back({ir::Opcode::MovImm, dst, dst, dst, imm});
      } else {
        int32_t imm = 0;
        if (!read_i32(code, avail, pos, imm)) { res.error = "Truncated mov imm32"; return res; }
        di.ir_ops.push_back({ir::Opcode::MovImm, dst, dst, dst, static_cast<uint32_t>(imm)});
      }
    } else if (op == 0x3D) {
      int32_t imm = 0;
      if (!read_i32(code, avail, pos, imm)) { res.error = "Truncated cmp rax, imm32"; return res; }
      di.ir_ops.push_back({ir::Opcode::CmpImm, ir::Reg::Rax, ir::Reg::Rax, ir::Reg::Rax, imm});
    } else if (op == 0x88) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated 88"; return res; }
      if (m.is_mem && m.has_index) {
        di.ir_ops.push_back({ir::Opcode::Store8Indexed, m.base, map_x86_reg(m.reg_field), m.index, m.disp});
      }
    } else if (op == 0x89 || op == 0x8B || op == 0x01 || op == 0x03 ||
               op == 0x31 || op == 0x33 || op == 0x39 || op == 0x85 || op == 0x8D) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated ModRM"; return res; }
      const ir::Reg r = map_x86_reg(m.reg_field);
      const ir::Reg rm = map_x86_reg(m.rm_field);
      const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);

      if (op == 0x89) {
        if (m.is_mem) di.ir_ops.push_back({ir::Opcode::Store64, m.base, r, ir::Reg::Rax, m.disp});
        else di.ir_ops.push_back({ir::Opcode::MovReg, rm, r});
      } else if (op == 0x8B) {
        if (m.is_mem && m.is_rip_rel) {
          const uint32_t target = static_cast<uint32_t>(static_cast<int64_t>(next_rva) + m.disp);
          if (image.is_rva_readonly(target)) {
            const auto* rsec = image.find_section_by_rva(target);
            di.ir_ops.push_back({ir::Opcode::LoadReadOnly64, r, ir::Reg::Rsi, ir::Reg::Rax,
                                 static_cast<int64_t>(target - rsec->virtual_address)});
          } else {
            di.ir_ops.push_back({ir::Opcode::Load64, r, ir::Reg::Rdi, ir::Reg::Rax, m.disp});
          }
        } else if (m.is_mem) {
          di.ir_ops.push_back({ir::Opcode::Load64, r, m.base, ir::Reg::Rax, m.disp});
        } else {
          di.ir_ops.push_back({ir::Opcode::MovReg, r, rm});
        }
      } else if (op == 0x8D && m.is_mem) {
        di.ir_ops.push_back({(m.base == ir::Reg::Rsp || m.base == ir::Reg::Rbp)
                                 ? ir::Opcode::LeaStack : ir::Opcode::AddImm,
                             r, m.base, ir::Reg::Rax, m.disp});
      } else if (op == 0x01 && !m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::AddReg, rm, rm, r});
      } else if (op == 0x03) {
        if (m.is_mem) {
          di.ir_ops.push_back({ir::Opcode::Load64, ir::Reg::R11, m.base, ir::Reg::Rax, m.disp});
          di.ir_ops.push_back({ir::Opcode::AddReg, r, r, ir::Reg::R11});
        } else {
          di.ir_ops.push_back({ir::Opcode::AddReg, r, r, rm});
        }
      } else if (op == 0x31 && !m.is_mem) {
        if (rm == r) di.ir_ops.push_back({ir::Opcode::MovImm, rm, rm, rm, 0});
        else di.ir_ops.push_back({ir::Opcode::XorReg, rm, rm, r});
      } else if (op == 0x33 && !m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::XorReg, r, r, rm});
      } else if (op == 0x39 && !m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::CmpReg, ir::Reg::Rax, rm, r});
      } else if (op == 0x85 && !m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::TestReg, ir::Reg::Rax, rm, r});
      }
    } else if (op == 0xC7) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated C7"; return res; }
      int32_t imm = 0;
      if (!read_i32(code, avail, pos, imm)) { res.error = "Truncated C7 imm32"; return res; }
      if (m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::MovImm, ir::Reg::R12, ir::Reg::R12, ir::Reg::R12,
                             static_cast<uint32_t>(imm)});
        di.ir_ops.push_back({rex_w ? ir::Opcode::Store64 : ir::Opcode::Store32,
                             m.base, ir::Reg::R12, ir::Reg::Rax, m.disp});
      } else {
        const ir::Reg rm = map_x86_reg(m.rm_field);
        di.ir_ops.push_back({ir::Opcode::MovImm, rm, rm, rm, static_cast<uint32_t>(imm)});
      }
    } else if (op == 0x83 || op == 0x81) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated 81/83"; return res; }
      int64_t imm = 0;
      if (op == 0x83) {
        if (pos >= avail) { res.error = "Truncated imm8"; return res; }
        imm = static_cast<int8_t>(code[pos++]);
      } else {
        int32_t d = 0;
        if (!read_i32(code, avail, pos, d)) { res.error = "Truncated imm32"; return res; }
        imm = d;
      }
      const ir::Reg rm = map_x86_reg(m.rm_field);
      const uint8_t subop = m.reg_field & 7;
      if (rm == ir::Reg::Rsp && subop == 5) stack_frame = static_cast<uint32_t>(imm);
      else if (rm == ir::Reg::Rsp && subop == 0) {}
      else if (subop == 0) di.ir_ops.push_back({ir::Opcode::AddImm, rm, rm, ir::Reg::Rax, imm});
      else if (subop == 5) di.ir_ops.push_back({ir::Opcode::SubImm, rm, rm, ir::Reg::Rax, imm});
      else if (subop == 7) di.ir_ops.push_back({ir::Opcode::CmpImm, ir::Reg::Rax, rm, ir::Reg::Rax, imm});
    } else if (op == 0xD1 || op == 0xC1) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated shift"; return res; }
      int64_t cnt = 1;
      if (op == 0xC1) {
        if (pos >= avail) { res.error = "Truncated shift imm8"; return res; }
        cnt = code[pos++];
      }
      if ((m.reg_field & 7) == 7 && !m.is_mem) {
        const ir::Reg rm = map_x86_reg(m.rm_field);
        di.ir_ops.push_back({ir::Opcode::SarImm, rm, rm, ir::Reg::Rax, cnt});
      }
    } else if (op == 0xFF) {
      ModRmMem m;
      if (!decode_modrm(code, avail, pos, rex_r, rex_x, rex_b, m)) { res.error = "Truncated FF"; return res; }
      const uint8_t subop = m.reg_field & 7;
      if (has_lock && subop == 0 && m.is_mem) {
        di.ir_ops.push_back({ir::Opcode::AtomicInc64, m.base, ir::Reg::Rax, ir::Reg::Rax, m.disp});
      } else if (subop == 0 && !m.is_mem) {
        const ir::Reg rm = map_x86_reg(m.rm_field);
        di.ir_ops.push_back({ir::Opcode::AddImm, rm, rm, ir::Reg::Rax, 1});
      } else if (subop == 1 && !m.is_mem) {
        const ir::Reg rm = map_x86_reg(m.rm_field);
        di.ir_ops.push_back({ir::Opcode::SubImm, rm, rm, ir::Reg::Rax, 1});
      }
    } else if (op == 0xEB || op == 0x7C || op == 0x74 || op == 0x75) {
      if (pos >= avail) { res.error = "Truncated rel8"; return res; }
      const int8_t rel = static_cast<int8_t>(code[pos++]);
      const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);
      di.target_rva = static_cast<uint32_t>(static_cast<int64_t>(next_rva) + rel);
      di.has_branch_target = true;
      block_starts.insert(di.target_rva);
      block_starts.insert(next_rva);
      const ir::Opcode br = (op == 0xEB) ? ir::Opcode::Jump
                          : (op == 0x7C) ? ir::Opcode::BranchLt
                          : (op == 0x74) ? ir::Opcode::BranchEq
                                         : ir::Opcode::BranchNe;
      di.ir_ops.push_back({br});
    } else if (op == 0xE9) {
      int32_t rel = 0;
      if (!read_i32(code, avail, pos, rel)) { res.error = "Truncated jmp rel32"; return res; }
      const uint32_t next_rva = entry_rva + static_cast<uint32_t>(pos);
      di.target_rva = static_cast<uint32_t>(static_cast<int64_t>(next_rva) + rel);
      di.has_branch_target = true;
      block_starts.insert(di.target_rva);
      block_starts.insert(next_rva);
      di.ir_ops.push_back({ir::Opcode::Jump});
    } else if (op == 0xE8) {
      int32_t rel = 0;
      if (!read_i32(code, avail, pos, rel)) { res.error = "Truncated call rel32"; return res; }
      di.ir_ops.push_back({ir::Opcode::CallExternal});
    } else {
      res.error = "Unsupported x86-64 opcode: 0x" + std::to_string(op);
      return res;
    }

    decoded.push_back(di);
    ++res.decoded_x86_insts;
  }

  res.decoded_bytes = static_cast<uint32_t>(pos);
  res.function.stack_frame_bytes = stack_frame;

  std::map<uint32_t, int32_t> rva_to_bb;
  int32_t cur_bb = -1;
  for (const auto& di : decoded) {
    if (block_starts.count(di.rva) || cur_bb < 0) {
      cur_bb = static_cast<int32_t>(res.function.blocks.size());
      rva_to_bb[di.rva] = cur_bb;
      ir::BasicBlock bb;
      bb.id = cur_bb;
      bb.label = "bb_" + std::to_string(cur_bb);
      res.function.blocks.push_back(bb);
    }
    for (auto inst : di.ir_ops) {
      if (di.has_branch_target) inst.target_block = static_cast<int32_t>(di.target_rva);
      res.function.blocks[cur_bb].instructions.push_back(inst);
    }
  }

  for (auto& bb : res.function.blocks) {
    for (auto& inst : bb.instructions) {
      if (inst.op == ir::Opcode::Jump || inst.op == ir::Opcode::BranchLt ||
          inst.op == ir::Opcode::BranchEq || inst.op == ir::Opcode::BranchNe ||
          inst.op == ir::Opcode::BranchLeU) {
        const auto it = rva_to_bb.find(static_cast<uint32_t>(inst.target_block));
        if (it == rva_to_bb.end()) {
          res.error = "Branch target outside decoded function";
          return res;
        }
        inst.target_block = it->second;
      }
    }
  }

  res.ok = true;
  return res;
}

} // namespace b0lt::decode
