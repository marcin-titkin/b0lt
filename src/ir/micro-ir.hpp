#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace b0lt::ir {

// Architectural x86-64 integer registers mapped 1:1 to AArch64 registers in emitter.
enum class Reg : uint8_t {
  Rax = 0, // x0
  Rcx = 1, // x1
  Rdx = 2, // x2
  Rbx = 3, // x3 (callee-saved in x86, mapped to x19 in emitter if needed)
  Rsp = 4, // sp (stack pointer)
  Rbp = 5, // x29 (frame pointer)
  Rsi = 6, // x4
  Rdi = 7, // x5
  R8  = 8, // x6
  R9  = 9, // x7
  R10 = 10, // x8
  R11 = 11, // x9
  Count = 12
};

enum class MemSpace : uint8_t {
  Unknown = 0,     // Conservative default: potentially shared across threads -> KEEP TSO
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
  LeaStack,        // dst = RSP + imm (creates a pointer to stack slot -> may escape!)
  AddReg,          // dst = src1 + src2
  AddImm,          // dst = src1 + imm
  SubImm,          // dst = src1 - imm
  MulReg,          // dst = src1 * src2
  XorReg,          // dst = src1 ^ src2
  Load64,          // dst = *(uint64_t*)(base + imm)
  Store64,         // *(uint64_t*)(base + imm) = src1
  LoadReadOnly64,  // dst = *(const uint64_t*)(base + imm) from .rdata
  AtomicInc64,     // lock inc *(uint64_t*)(base + imm) — always strong
  FenceTso,        // explicit mfence / loop-boundary barrier
  CmpReg,          // flags = cmp(src1, src2)
  TestReg,         // flags = test(src1, src2)
  BranchLt,        // if (lt) goto target_block
  BranchEq,        // if (eq) goto target_block
  BranchNe,        // if (ne) goto target_block
  Jump,            // goto target_block
  CallExternal,    // opaque external call (may escape registers / synchronize)
  Ret              // return Rax
};

struct Instruction {
  Opcode op = Opcode::Ret;
  Reg dst = Reg::Rax;
  Reg src1 = Reg::Rax;
  Reg src2 = Reg::Rax;
  int64_t imm = 0;
  int32_t target_block = -1;

  // Analysis metadata populated by Safe TSO Elision pass:
  MemSpace mem_space = MemSpace::Unknown;
  TsoPolicy tso_policy = TsoPolicy::RequireTso;
  bool is_aligned = true;

  bool is_memory_access() const {
    return op == Opcode::Load64 || op == Opcode::Store64 ||
           op == Opcode::LoadReadOnly64 || op == Opcode::AtomicInc64;
  }

  bool is_terminator() const {
    return op == Opcode::BranchLt || op == Opcode::BranchEq ||
           op == Opcode::BranchNe || op == Opcode::Jump || op == Opcode::Ret;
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

inline const char* reg_name(Reg r) {
  switch (r) {
    case Reg::Rax: return "rax";
    case Reg::Rcx: return "rcx";
    case Reg::Rdx: return "rdx";
    case Reg::Rbx: return "rbx";
    case Reg::Rsp: return "rsp";
    case Reg::Rbp: return "rbp";
    case Reg::Rsi: return "rsi";
    case Reg::Rdi: return "rdi";
    case Reg::R8:  return "r8";
    case Reg::R9:  return "r9";
    case Reg::R10: return "r10";
    case Reg::R11: return "r11";
    default:       return "unknown";
  }
}

} // namespace b0lt::ir
