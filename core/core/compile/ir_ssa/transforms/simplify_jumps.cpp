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
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include "core/ds/disjoint_set.hpp"

namespace pepp::tc::ssa {

void simplify_jumps(Function &fn) {
  // Indexed by Block::id. A set holds the empty blocks leading to one block, which represents it.
  bts::DisjointSet ends(fn.blocks.size());
  for (const Block *block : fn.blocks)
    if (block->ins.empty() && block->jump.op == JumpOp::Jump)
      ends.unite(block->id, block->jump.targets.front().block->id);
  for (Block *block : fn.blocks) {
    const std::span<BlockCall> targets = block->jump.successors();
    for (BlockCall &target : targets) target.block = fn.blocks[ends.find(target.block->id)];
    Block *const first = targets.empty() ? nullptr : targets.front().block;
    if (first && std::ranges::all_of(targets, [&](const BlockCall &target) { return target.block == first; }))
      block->jump = {JumpOp::Jump, {}, {BlockCall{first}}};
  }
  remove_unreachable_blocks(fn);
}

} // namespace pepp::tc::ssa
