#include "aarch64-emitter.hpp"
#include "../tso/tso-elision-pass.hpp"

#include <cassert>
#include <iostream>

using namespace b0lt::ir;
using namespace b0lt::tso;
using namespace b0lt::emit;

int main() {
  Function fn;
  fn.name = "mixed_kernel";
  fn.stack_frame_bytes = 32;

  BasicBlock b0;
  b0.label = "entry";
  // Local stack write/read (safe to relax) + shared write via Rdi (must keep TSO)
  b0.instructions.push_back({Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 42});
  b0.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 0});
  b0.instructions.push_back({Opcode::Load64, Reg::R8, Reg::Rsp, Reg::Rax, 0});
  b0.instructions.push_back({Opcode::Store64, Reg::Rdi, Reg::R8, Reg::Rax, 0});
  b0.instructions.push_back({Opcode::Ret});
  fn.blocks.push_back(b0);

  run_safe_tso_elision(fn);

  const auto full = emit_aarch64_function(fn, "k_full", EmitMode::FullTso);
  const auto unsafe = emit_aarch64_function(fn, "k_unsafe", EmitMode::UnsafeNoTso);
  const auto safe = emit_aarch64_function(fn, "k_safe", EmitMode::SafeRelaxedTso);

  assert(full.stats.tso_mem_insts == 3 && full.stats.relaxed_mem_insts == 0);
  assert(unsafe.stats.tso_mem_insts == 0 && unsafe.stats.relaxed_mem_insts == 3);
  assert(safe.stats.tso_mem_insts == 1 && safe.stats.relaxed_mem_insts == 2);

  assert(safe.assembly.find("str x9, [sp, #0]") != std::string::npos);
  assert(safe.assembly.find("ldr x4, [sp, #0]") != std::string::npos);
  assert(safe.assembly.find("stlur x4, [x0, #0]") != std::string::npos);

  std::cout << "[PASS] aarch64-emitter.test (3 modes verified)\n";
  return 0;
}
