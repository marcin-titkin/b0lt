// SPDX-License-Identifier: MIT
#pragma once

#include <FEXCore/fextl/memory.h>
#include <FEXCore/fextl/vector.h>

#include <cstdint>

namespace FEXCore::IR {
class Pass;

struct ReadOnlyRange {
  uint64_t Start {};
  uint64_t End {}; // exclusive
};

struct SafeTsoElisionStats {
  uint64_t TotalTsoMemOps {};
  uint64_t ElidedStackLoads {};
  uint64_t ElidedStackStores {};
  uint64_t ElidedReadOnlyLoads {};
  uint64_t KeptSharedOrEscaped {};
  uint64_t BlocksWithStackEscape {};

  [[nodiscard]] uint64_t TotalElided() const {
    return ElidedStackLoads + ElidedStackStores + ElidedReadOnlyLoads;
  }
};

fextl::unique_ptr<Pass> CreateSafeTsoElisionPass(
    fextl::vector<ReadOnlyRange> ReadOnlyRanges = {},
    SafeTsoElisionStats* OutStats = nullptr);
} // namespace FEXCore::IR
