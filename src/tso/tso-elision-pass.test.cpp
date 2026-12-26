#include "tso-elision-pass.hpp"

#include <cassert>
#include <iostream>

using namespace b0lt::ir;
using namespace b0lt::tso;

namespace {

void test_non_escaping_stack_loop_is_relaxed() {
  Function fn;
  fn.name = "stack_physics_loop";
  fn.stack_frame_bytes = 64;

  BasicBlock entry;
  entry.label = "entry";
  // Store initial accumulators on stack [rsp+0], [rsp+8]
  entry.instructions.push_back({Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 1});
  entry.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 0});
  entry.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 8});
  entry.instructions.push_back({Opcode::MovImm, Reg::Rcx, Reg::Rcx, Reg::Rcx, 0});
  fn.blocks.push_back(entry);

  BasicBlock loop;
  loop.label = "loop";
  // Load stack locals + .rdata LUT, compute, store back to stack locals
  loop.instructions.push_back({Opcode::Load64, Reg::R8, Reg::Rsp, Reg::Rax, 0});
  loop.instructions.push_back({Opcode::Load64, Reg::R9, Reg::Rsp, Reg::Rax, 8});
  loop.instructions.push_back({Opcode::LoadReadOnly64, Reg::R10, Reg::Rdi, Reg::Rax, 0});
  loop.instructions.push_back({Opcode::AddReg, Reg::R8, Reg::R8, Reg::R10, 0});
  loop.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::R8, Reg::Rax, 0});
  loop.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::R9, Reg::Rax, 8});
  loop.instructions.push_back({Opcode::AddImm, Reg::Rcx, Reg::Rcx, Reg::Rax, 1});
  loop.instructions.push_back({Opcode::CmpReg, Reg::Rax, Reg::Rcx, Reg::Rdx, 0});
  loop.instructions.push_back({Opcode::BranchLt, Reg::Rax, Reg::Rax, Reg::Rax, 0, 1});
  fn.blocks.push_back(loop);

  BasicBlock exit_blk;
  exit_blk.label = "exit";
  exit_blk.instructions.push_back({Opcode::Load64, Reg::Rax, Reg::Rsp, Reg::Rax, 0});
  exit_blk.instructions.push_back({Opcode::Ret});
  fn.blocks.push_back(exit_blk);

  const auto stats = run_safe_tso_elision(fn);
  assert(fn.blocks[1].is_loop_header);
  assert(stats.total_mem_ops == 8);
  assert(stats.relaxed_stack_local == 7);
  assert(stats.relaxed_readonly == 1);
  assert(stats.kept_shared_or_escaped == 0);
  assert(stats.elision_percent() == 100.0);
}

void test_escaped_stack_slot_keeps_tso() {
  Function fn;
  fn.name = "escaped_slot_test";
  fn.stack_frame_bytes = 32;

  BasicBlock b0;
  b0.label = "entry";
  // &slot8 escapes via external call (rcx = rsp + 8; call external)
  b0.instructions.push_back({Opcode::LeaStack, Reg::Rcx, Reg::Rsp, Reg::Rax, 8});
  b0.instructions.push_back({Opcode::CallExternal});
  // Access to [rsp+8] MUST keep TSO; access to [rsp+16] stays relaxed!
  b0.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 8});
  b0.instructions.push_back({Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 16});
  b0.instructions.push_back({Opcode::Ret});
  fn.blocks.push_back(b0);

  const auto stats = run_safe_tso_elision(fn);
  assert(!stats.entire_frame_escaped);
  assert(stats.kept_shared_or_escaped == 1);
  assert(stats.relaxed_stack_local == 1);
  assert(fn.blocks[0].instructions[2].tso_policy == TsoPolicy::RequireTso);
  assert(fn.blocks[0].instructions[3].tso_policy == TsoPolicy::Relaxed);
}

void test_shared_heap_and_atomics_never_relaxed() {
  Function fn;
  fn.name = "shared_and_atomic_test";
  fn.stack_frame_bytes = 16;

  BasicBlock b0;
  b0.label = "entry";
  // Rdi is an incoming shared pointer (NonStack)
  b0.instructions.push_back({Opcode::Store64, Reg::Rdi, Reg::Rax, Reg::Rax, 0});
  b0.instructions.push_back({Opcode::Load64, Reg::R8, Reg::Rdi, Reg::Rax, 8});
  b0.instructions.push_back({Opcode::AtomicInc64, Reg::Rdi, Reg::Rax, Reg::Rax, 16});
  b0.instructions.push_back({Opcode::Ret});
  fn.blocks.push_back(b0);

  const auto stats = run_safe_tso_elision(fn);
  assert(stats.total_mem_ops == 3);
  assert(stats.total_relaxed() == 0);
  assert(stats.kept_shared_or_escaped == 2);
  assert(stats.kept_atomic == 1);
}

} // namespace

int main() {
  test_non_escaping_stack_loop_is_relaxed();
  test_escaped_stack_slot_keeps_tso();
  test_shared_heap_and_atomics_never_relaxed();
  std::cout << "[PASS] tso-elision-pass.test (3/3 invariants verified)\n";
  return 0;
}
