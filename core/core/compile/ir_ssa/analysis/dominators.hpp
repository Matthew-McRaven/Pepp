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

// A change to the blocks or terminators invalidates the tree.
class DominatorTree {
public:
  DominatorTree(const Function &fn, const ControlFlowGraph &cfg);

  // Returns the immediate dominator, or null for an unreachable or entry block.
  Block *idom(const Block *block) const;
  // Returns the immediately dominated blocks in layout order.
  std::span<Block *const> children(const Block *block) const;
  // An unreachable block dominates only itself and has no other dominator.
  bool dominates(const Block *a, const Block *b) const;
  // Returns true if the two blocks differ and the first dominates the second.
  bool properly_dominates(const Block *a, const Block *b) const;
  // Returns the non-null block if one is null, and null if the blocks differ and either is unreachable.
  const Block *find_nearest_common_dominator(const Block *a, const Block *b) const;

private:
  struct DominatorTreeNode {
    Block *idom = nullptr;
    u32 level = 0;
  };

  const DominatorTreeNode &node(const Block *block) const { return _nodes.at(block->id); }
  // Returns the depth in the tree, or zero for an unreachable or entry block.
  u32 level(const Block *block) const;
  // Returns the nearest common dominator of two blocks, or the second block if the first is null. Both idom chains must
  // reach the entry block.
  Block *intersect(const ControlFlowGraph &cfg, Block *a, Block *b) const;

  // Indexed by Block::id.
  std::vector<DominatorTreeNode> _nodes;
  // Indexed by Block::id. Each edge points from a block to a child.
  bts::VecGraph<Block *> _children;
};

} // namespace pepp::tc::ssa
