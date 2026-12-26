#pragma once

#include "micro-ir.hpp"

namespace b0lt::ir {

// Rebuilds predecessor/successor edges and identifies loop headers via DFS back-edges.
void build_cfg(Function& fn);

} // namespace b0lt::ir
