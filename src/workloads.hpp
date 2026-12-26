#pragma once

#include "ir/micro-ir.hpp"

namespace b0lt::workloads {

// Workload 1: Representative x86-64 game-engine hot loop (particle/physics integration).
// Signature: uint64_t fn(uint64_t* shared_out [Rdi], const uint64_t* rdata_lut [Rsi], uint64_t iters [Rdx])
// Heavy stack-frame temporaries (position, velocity, accel, scratch) + .rdata LUT + 1 shared output store.
inline ir::Function make_game_physics_hot_loop() {
  using namespace ir;
  Function fn;
  fn.name = "game_physics_hot_loop";
  fn.stack_frame_bytes = 64;

  // BB0: Initialize 4 stack-local state variables (x, y, vx, vy) + loop counter Rcx=0
  BasicBlock entry;
  entry.label = "entry";
  entry.instructions = {
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 17},
      {Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 0},
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 31},
      {Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 8},
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 3},
      {Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 16},
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 5},
      {Opcode::Store64, Reg::Rsp, Reg::Rax, Reg::Rax, 24},
      {Opcode::MovImm, Reg::Rcx, Reg::Rcx, Reg::Rcx, 0},
  };
  fn.blocks.push_back(entry);

  // BB1: Hot loop — 4 stack loads, 2 .rdata LUT loads, arithmetic, 4 stack stores, 1 shared store
  BasicBlock loop;
  loop.label = "loop";
  loop.instructions = {
      {Opcode::Load64, Reg::R8, Reg::Rsp, Reg::Rax, 0},
      {Opcode::Load64, Reg::R9, Reg::Rsp, Reg::Rax, 8},
      {Opcode::Load64, Reg::R10, Reg::Rsp, Reg::Rax, 16},
      {Opcode::Load64, Reg::R11, Reg::Rsp, Reg::Rax, 24},
      {Opcode::LoadReadOnly64, Reg::Rbx, Reg::Rsi, Reg::Rax, 0},
      {Opcode::AddReg, Reg::R10, Reg::R10, Reg::Rbx, 0},
      {Opcode::LoadReadOnly64, Reg::Rbx, Reg::Rsi, Reg::Rax, 8},
      {Opcode::AddReg, Reg::R11, Reg::R11, Reg::Rbx, 0},
      {Opcode::AddReg, Reg::R8, Reg::R8, Reg::R10, 0},
      {Opcode::AddReg, Reg::R9, Reg::R9, Reg::R11, 0},
      {Opcode::XorReg, Reg::R10, Reg::R10, Reg::R9, 0},
      {Opcode::Store64, Reg::Rsp, Reg::R8, Reg::Rax, 0},
      {Opcode::Store64, Reg::Rsp, Reg::R9, Reg::Rax, 8},
      {Opcode::Store64, Reg::Rsp, Reg::R10, Reg::Rax, 16},
      {Opcode::Store64, Reg::Rsp, Reg::R11, Reg::Rax, 24},
      // Publish summary to shared buffer (MUST KEEP TSO in safe_relaxed_tso!)
      {Opcode::Store64, Reg::Rdi, Reg::R8, Reg::Rax, 0},
      {Opcode::AddImm, Reg::Rcx, Reg::Rcx, Reg::Rax, 1},
      {Opcode::CmpReg, Reg::Rax, Reg::Rcx, Reg::Rdx, 0},
      {Opcode::BranchLt, Reg::Rax, Reg::Rax, Reg::Rax, 0, 1},
  };
  fn.blocks.push_back(loop);

  // BB2: Return final accumulator
  BasicBlock exit_blk;
  exit_blk.label = "exit";
  exit_blk.instructions = {
      {Opcode::Load64, Reg::Rax, Reg::Rsp, Reg::Rax, 0},
      {Opcode::Load64, Reg::R8, Reg::Rsp, Reg::Rax, 8},
      {Opcode::AddReg, Reg::Rax, Reg::Rax, Reg::R8, 0},
      {Opcode::Ret},
  };
  fn.blocks.push_back(exit_blk);

  return fn;
}

// Workload 2: Multi-threaded producer publish step (shared data + shared flag).
// Signature: uint64_t fn(uint64_t* shared_buf [Rdi], uint64_t value [Rsi])
// shared_buf[0] = payload, shared_buf[1] = ready_flag (BOTH MUST KEEP TSO!)
inline ir::Function make_mt_producer_publish() {
  using namespace ir;
  Function fn;
  fn.name = "mt_producer_publish";
  fn.stack_frame_bytes = 16;

  BasicBlock b0;
  b0.label = "entry";
  b0.instructions = {
      // Local stack computation (relaxed)
      {Opcode::Store64, Reg::Rsp, Reg::Rsi, Reg::Rax, 0},
      {Opcode::Load64, Reg::R8, Reg::Rsp, Reg::Rax, 0},
      // Shared payload store BEFORE shared flag store (MUST KEEP TSO!)
      {Opcode::Store64, Reg::Rdi, Reg::R8, Reg::Rax, 0},
      {Opcode::Store64, Reg::Rdi, Reg::R8, Reg::Rax, 8},
      {Opcode::MovReg, Reg::Rax, Reg::R8, Reg::Rax, 0},
      {Opcode::Ret},
  };
  fn.blocks.push_back(b0);
  return fn;
}

// Workload 3: Multi-threaded consumer read step (shared flag -> shared payload).
// Signature: uint64_t fn(uint64_t* shared_buf [Rdi], uint64_t expected [Rsi])
// Returns 1 if observed ready_flag == expected && payload != expected (ORDERING VIOLATION!), else 0.
inline ir::Function make_mt_consumer_check() {
  using namespace ir;
  Function fn;
  fn.name = "mt_consumer_check";
  fn.stack_frame_bytes = 16;

  BasicBlock b0;
  b0.label = "entry";
  b0.instructions = {
      // Read ready_flag first, then payload (both shared -> MUST KEEP TSO!)
      {Opcode::Load64, Reg::R8, Reg::Rdi, Reg::Rax, 8},
      {Opcode::Load64, Reg::R9, Reg::Rdi, Reg::Rax, 0},
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 0},
      {Opcode::CmpReg, Reg::Rax, Reg::R8, Reg::Rsi, 0},
      {Opcode::BranchNe, Reg::Rax, Reg::Rax, Reg::Rax, 0, 2},
  };
  fn.blocks.push_back(b0);

  BasicBlock check_payload;
  check_payload.label = "check_payload";
  check_payload.instructions = {
      {Opcode::CmpReg, Reg::Rax, Reg::R9, Reg::Rsi, 0},
      {Opcode::BranchNe, Reg::Rax, Reg::Rax, Reg::Rax, 0, 3},
      {Opcode::Jump, Reg::Rax, Reg::Rax, Reg::Rax, 0, 2},
  };
  fn.blocks.push_back(check_payload);

  BasicBlock ok;
  ok.label = "ok";
  ok.instructions = {
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 0},
      {Opcode::Ret},
  };
  fn.blocks.push_back(ok);

  BasicBlock violation;
  violation.label = "violation";
  violation.instructions = {
      {Opcode::MovImm, Reg::Rax, Reg::Rax, Reg::Rax, 1},
      {Opcode::Ret},
  };
  fn.blocks.push_back(violation);

  return fn;
}

} // namespace b0lt::workloads
