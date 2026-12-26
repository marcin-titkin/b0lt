#pragma once

#include "../ir/micro-ir.hpp"
#include "stack-escape-analyzer.hpp"

#include <cstdint>

namespace b0lt::tso {

struct TsoElisionStats {
  uint32_t total_mem_ops = 0;
  uint32_t relaxed_stack_local = 0;
  uint32_t relaxed_readonly = 0;
  uint32_t kept_shared_or_escaped = 0;
  uint32_t kept_atomic = 0;
  bool entire_frame_escaped = false;

  uint32_t total_relaxed() const {
    return relaxed_stack_local + relaxed_readonly;
  }

  double elision_percent() const {
    if (total_mem_ops == 0) return 0.0;
    return 100.0 * static_cast<double>(total_relaxed()) /
           static_cast<double>(total_mem_ops);
  }
};

// Runs CFG build + conservative stack-escape analysis and annotates every memory
// instruction with MemSpace and TsoPolicy.
TsoElisionStats run_safe_tso_elision(ir::Function& fn);

} // namespace b0lt::tso
