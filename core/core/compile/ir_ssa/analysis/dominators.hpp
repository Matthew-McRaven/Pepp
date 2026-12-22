/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <span>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/graph/vec_graph.hpp"

namespace pepp::tc::ssa {

// The dominator tree of a function's blocks. Adding or removing a block, or changing a jump, invalidates the tree.
class DominatorTree {
public:
  // Callers must build the graph from the function's current state.
  DominatorTree(const Function &fn, const ControlFlowGraph &cfg);

  // Returns the immediate dominator, or null for an unreachable or start block.
  Block *idom(const Block *block) const;
  // Returns the immediately dominated blocks in layout order.
  std::span<Block *const> children(const Block *block) const;
  // Returns the depth in the tree, or zero for an unreachable or start block.
  u32 level(const Block *block) const;
  // Returns true if every path from the start block to the second argument passes through the first.
  // An unreachable block dominates only itself and has no other dominator.
  bool dominates(const Block *a, const Block *b) const;
  // Returns true if the two blocks differ and the first dominates the second.
  bool properly_dominates(const Block *a, const Block *b) const;
  // Returns the nearest common dominator of two blocks, or the non-null argument if one is null.
  // Returns null if the blocks differ and either is unreachable.
  Block *find_nearest_common_dominator(Block *a, Block *b) const;

  bool operator==(const DominatorTree &) const = default;

private:
  struct DominatorTreeNode {
    Block *idom = nullptr;
    u32 level = 0;

    bool operator==(const DominatorTreeNode &) const = default;
  };

  const DominatorTreeNode &node(const Block *block) const { return _nodes.at(block->id); }
  // Returns the nearest common dominator of two blocks, or the second argument if the first is null.
  // Both idom chains must reach the start block.
  Block *intersect(const ControlFlowGraph &cfg, Block *a, Block *b) const;

  // Indexed by Block::id.
  std::vector<DominatorTreeNode> _nodes;
  // Indexed by Block::id. Each edge points from a block to a child.
  VecGraph<Block *> _children;
};

} // namespace pepp::tc::ssa
