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
#include "core/integers.h"

namespace pepp::tc::ssa {

// One loop for each target of a back edge, an edge to a block at or before its source in reverse postorder. Unlike
// LLVM's LoopInfo, counts an irreducible cycle as a loop of the first header reached. A change to the blocks or
// terminators invalidates the loops.
class LoopInfo {
public:
  LoopInfo(const Function &fn, const ControlFlowGraph &cfg);

  // The loop's blocks in layout order, the header included. Empty for a block heading no loop.
  std::span<Block *const> blocks(const Block *header) const;
  // Returns 10 to the power of the number of loops containing the block, saturating on u64 overflow.
  u64 loop_weight(const Block *block) const;
  // Stable-sorts the blocks by increasing loop_weight().
  void sort_by_weight(std::span<Block *> blocks) const;

private:
  // Indexed by Block::id. Each edge points from a header to a block of its loop.
  bts::VecGraph<Block *> _blocks;
  // Indexed by Block::id.
  std::vector<u64> _weights;
};

} // namespace pepp::tc::ssa
