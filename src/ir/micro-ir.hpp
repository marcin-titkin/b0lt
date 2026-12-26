#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace b0lt::ir {

// Architectural x86-64 integer registers (Rax..R15) and SSE2 scalar float registers (Xmm0..Xmm8).
enum class Reg : uint8_t {
  Rax = 0, Rcx = 1, Rdx = 2, Rbx = 3,
  Rsp = 4, Rbp = 5, Rsi = 6, Rdi = 7,
  R8  = 8, R9  = 9, R10 = 10, R11 = 11,
  R12 = 12, R13 = 13, R14 = 14, R15 = 15,
  Xmm0 = 16, Xmm1 = 17, Xmm2 = 18, Xmm3 = 19,
  Xmm4 = 20, Xmm5 = 21, Xmm6 = 22, Xmm7 = 23,
  Xmm8 = 24, XmmTmp = 25,
  Count = 26
};

enum class MemSpace : uint8_t {
  Unknown = 0,     // Conservative default: potentially shared -> KEEP TSO
  StackLocal = 1,  // Proven non-escaping stack slot -> SAFE TO RELAX TSO
  ReadOnly = 2,    // Proven .rdata / immutable section -> SAFE TO RELAX TSO
  Shared = 3       // Explicitly shared / escaped / heap -> KEEP TSO
};

enum class TsoPolicy : uint8_t {
  RequireTso = 0,  // Emit LDAPR/STLR or DMB (strong x86-TSO ordering)
  Relaxed = 1      // Emit plain LDR/STR (weak ARM64 ordering, proven safe)
};

enum class Opcode : uint8_t {
  MovImm,          // dst = imm
  MovReg,          // dst = src1
  LeaStack,        // dst = RSP + imm
  AddReg,          // dst = src1 + src2
  AddImm,          // dst = src1 + imm
  SubImm,          // dst = src1 - imm (sets flags)
  MulReg,          // dst = src1 * src2
  XorReg,          // dst = src1 ^ src2
  SarImm,          // dst = (int64_t)src1 >> imm
  CmovGe,          // if (ge) dst = src1
  CmovAe,          // if (hs/ae) dst = src1
  Load64,          // dst = *(uint64_t*)(src1 + imm)
  Store64,         // *(uint64_t*)(dst + imm) = src1
  Store32,         // *(uint32_t*)(dst + imm) = (uint32_t)src1
  Store8Indexed,   // *(uint8_t*)(dst + src2 + imm) = (uint8_t)src1
  LoadReadOnly64,  // dst = *(const uint64_t*)(src1 + imm)
  // SSE2 scalar float32 -> ARM64 NEON
  MovF32Bits,      // xmm_dst = bit_cast<float>((uint32_t)imm)
  MovF32Reg,       // xmm_dst = xmm_src1
  LoadF32,         // xmm_dst = *(float*)(src1 + imm)
  StoreF32,        // *(float*)(dst + imm) = xmm_src1
  AddF32,          // xmm_dst = xmm_src1 + xmm_src2
  SubF32,          // xmm_dst = xmm_src1 - xmm_src2
  MulF32,          // xmm_dst = xmm_src1 * xmm_src2
  DivF32,          // xmm_dst = xmm_src1 / xmm_src2
  CvtI64ToF32,     // xmm_dst = (float)(int64_t)src1
  CvtF32ToI64,     // dst = (int64_t)xmm_src1
  CmpF32,          // fcmp(xmm_src1, xmm_src2)
  // Sync & control flow
  AtomicInc64,     // lock inc *(uint64_t*)(dst + imm)
  FenceTso,        // explicit dmb ish
  CmpReg,          // cmp(src1, src2)
  CmpImm,          // cmp(src1, imm)
  TestReg,         // tst(src1, src2)
  BranchLt,        // if (lt) goto target_block
  BranchEq,        // if (eq) goto target_block
  BranchNe,        // if (ne) goto target_block
  BranchLeU,       // if (ls / jbe) goto target_block
  Jump,            // goto target_block
  CallExternal,    // opaque external call
  Ret              // return Rax
};

struct Instruction {
  Opcode op = Opcode::Ret;
  Reg dst = Reg::Rax;
  Reg src1 = Reg::Rax;
  Reg src2 = Reg::Rax;
  int64_t imm = 0;
  int32_t target_block = -1;

  MemSpace mem_space = MemSpace::Unknown;
  TsoPolicy tso_policy = TsoPolicy::RequireTso;
  bool is_aligned = true;

  bool is_memory_access() const {
    return op == Opcode::Load64 || op == Opcode::Store64 || op == Opcode::Store32 ||
           op == Opcode::Store8Indexed || op == Opcode::LoadReadOnly64 ||
           op == Opcode::LoadF32 || op == Opcode::StoreF32 || op == Opcode::AtomicInc64;
  }

  bool is_terminator() const {
    return op == Opcode::BranchLt || op == Opcode::BranchEq ||
           op == Opcode::BranchNe || op == Opcode::BranchLeU ||
           op == Opcode::Jump || op == Opcode::Ret;
  }
};

struct BasicBlock {
  int32_t id = 0;
  std::string label;
  std::vector<Instruction> instructions;
  std::vector<int32_t> successors;
  std::vector<int32_t> predecessors;
  bool is_loop_header = false;
};

struct Function {
  std::string name;
  uint32_t stack_frame_bytes = 0;
  std::vector<BasicBlock> blocks;
};

} // namespace b0lt::ir
