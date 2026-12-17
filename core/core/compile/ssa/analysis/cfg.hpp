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
#include "core/compile/ssa/function.hpp"

namespace pepp::tc::ssa {

// Returns the blocks reachable from the start block, in postorder. Throws std::logic_error if the jump of a reachable
// block targets one outside the function.
std::vector<Block *> post_order(const Function &fn);

// The control flow between the blocks of a function. Adding or removing a block, or changing a jump, invalidates the
// graph.
class ControlFlowGraph {
public:
  std::vector<Block *> rpo;

  // Omits unreachable blocks from rpo, but preds() returns them. Throws std::logic_error if a jump targets a block
  // outside the function.
  explicit ControlFlowGraph(const Function &fn);
  // Returns the block's predecessors in layout order. Each predecessor appears once, even if both targets of its brif
  // are the block. Throws std::out_of_range if Block::id is not less than the graph's block count.
  std::span<Block *const> preds(const Block *block) const;

private:
  void fill_preds(const Function &fn);

  std::vector<Block *> _preds;
  // _preds[_offsets[id], _offsets[id + 1]) are the predecessors of block id.
  std::vector<u32> _offsets;
};

} // namespace pepp::tc::ssa
