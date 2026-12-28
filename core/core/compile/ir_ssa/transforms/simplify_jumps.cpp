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

#include "core/compile/ir_ssa/transforms/simplify_jumps.hpp"
#include <algorithm>
#include <span>
#include "core/compile/ir_ssa/transforms/remove_unreachable_blocks.hpp"
#include "core/ds/disjoint_set.hpp"

namespace pepp::tc::ssa {

void simplify_jumps(Function &fn) {
  // Indexed by Block::id. A set holds the empty blocks leading to one block, which represents it.
  bts::DisjointSet ends(fn.blocks.size());
  for (const Block *block : fn.blocks)
    if (block->ins.empty() && block->terminator.op == TerminatorOp::Jump)
      ends.unite(block->id, block->terminator.successors.front().block->id);
  for (Block *block : fn.blocks) {
    const std::span<BlockCall> successors = block->terminator.successors;
    for (BlockCall &successor : successors) successor.block = fn.blocks[ends.find(successor.block->id)];
    Block *const first = successors.empty() ? nullptr : successors.front().block;
    if (first && std::ranges::all_of(successors, [&](const BlockCall &successor) { return successor.block == first; }))
      block->terminator = {TerminatorOp::Jump, {}, {BlockCall{first}}};
  }
  remove_unreachable_blocks(fn);
}

} // namespace pepp::tc::ssa
