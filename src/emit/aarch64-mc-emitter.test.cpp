#include "aarch64-mc-emitter.hpp"
#include "../tso/tso-elision-pass.hpp"

#include <cassert>
#include <iostream>

using namespace b0lt::ir;
using namespace b0lt::tso;
using namespace b0lt::emit;

int main() {
  Function fn;
  fn.name = "mc_test";
  fn.stack_frame_bytes = 16;

  BasicBlock b0;
  b0.label = "entry";
  b0.instructions = {
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 42},
      {Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 0}, // stack local -> str
      {Opcode::Store64, Reg::Rcx, Reg::Rax, Reg::Rax, 0}, // shared -> stlur
      {Opcode::Ret},
  };
  fn.blocks.push_back(b0);

  run_safe_tso_elision(fn);
  const auto mc = emit_aarch64_machine_code(fn, EmitMode::SafeRelaxedTso);
  assert(mc.ok);
  assert(mc.stats.relaxed_mem_insts == 1);
  assert(mc.stats.tso_mem_insts == 1);
  // Word 0: sub sp, sp, #16 (0xD10043FF)
  assert(mc.words[0] == 0xD10043FFu);
  // Word 1: movz x9, #42 (0xD2800549)
  assert(mc.words[1] == 0xD2800549u);
  // Word 2: str x9, [sp, #0] (0xF90003E9)
  assert(mc.words[2] == 0xF90003E9u);
  // Word 3: stlur x9, [x3, #0] (0xD9000069)
  assert(mc.words[3] == 0xD9000069u);
  // Last word: ret (0xD65F03C0)
  assert(mc.words.back() == 0xD65F03C0u);

  std::cout << "[PASS] aarch64-mc-emitter.test (" << mc.words.size()
            << " raw ARM64 opcodes verified)\n";
  return 0;
}
