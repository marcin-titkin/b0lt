#include "cfg-builder.hpp"

#include <algorithm>
#include <vector>

namespace b0lt::ir {

namespace {

void add_edge(Function& fn, int32_t from, int32_t to) {
  if (to < 0 || static_cast<size_t>(to) >= fn.blocks.size()) {
    return;
  }
  auto& succs = fn.blocks[from].successors;
  if (std::find(succs.begin(), succs.end(), to) == succs.end()) {
    succs.push_back(to);
  }
  auto& preds = fn.blocks[to].predecessors;
  if (std::find(preds.begin(), preds.end(), from) == preds.end()) {
    preds.push_back(from);
  }
}

void detect_back_edges_dfs(Function& fn, int32_t u, std::vector<uint8_t>& color) {
  // 0 = unvisited, 1 = on recursion stack (gray), 2 = finished (black)
  color[u] = 1;
  for (int32_t v : fn.blocks[u].successors) {
    if (color[v] == 1) {
      fn.blocks[v].is_loop_header = true;
    } else if (color[v] == 0) {
      detect_back_edges_dfs(fn, v, color);
    }
  }
  color[u] = 2;
}

} // namespace

void build_cfg(Function& fn) {
  const size_t n = fn.blocks.size();
  for (size_t i = 0; i < n; ++i) {
    fn.blocks[i].id = static_cast<int32_t>(i);
    fn.blocks[i].successors.clear();
    fn.blocks[i].predecessors.clear();
    fn.blocks[i].is_loop_header = false;
  }

  for (size_t i = 0; i < n; ++i) {
    const auto& insts = fn.blocks[i].instructions;
    if (insts.empty()) {
      if (i + 1 < n) {
        add_edge(fn, static_cast<int32_t>(i), static_cast<int32_t>(i + 1));
      }
      continue;
    }

    const auto& last = insts.back();
    switch (last.op) {
      case Opcode::Jump:
        add_edge(fn, static_cast<int32_t>(i), last.target_block);
        break;
      case Opcode::BranchLt:
      case Opcode::BranchEq:
      case Opcode::BranchNe:
      case Opcode::BranchLeU:
        add_edge(fn, static_cast<int32_t>(i), last.target_block);
        if (i + 1 < n) {
          add_edge(fn, static_cast<int32_t>(i), static_cast<int32_t>(i + 1));
        }
        break;
      case Opcode::Ret:
        break;
      default:
        if (i + 1 < n) {
          add_edge(fn, static_cast<int32_t>(i), static_cast<int32_t>(i + 1));
        }
        break;
    }
  }

  if (n > 0) {
    std::vector<uint8_t> color(n, 0);
    detect_back_edges_dfs(fn, 0, color);
  }
}

} // namespace b0lt::ir
