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

#include "core/compile/ir_ssa/transforms/build_tac.hpp"
#include <span>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns the number of edges entering each block, indexed by Block::id. Counts two targets of one jump as two edges.
std::vector<u32> count_incoming_edges(const Function &fn) {
  std::vector<u32> ret(fn.blocks.size());
  for (const Block *block : fn.blocks)
    for (const BlockCall &target : block->jump.successors()) ++ret[target.block->id];
  return ret;
}

// Replaces the arguments of an edge with copies. Adds a block to the edge if neither its source nor its target can hold
// the copies.
void place_copies(Function &fn, Block &pred, BlockCall &target, std::span<const u32> incoming) {
  const std::vector<Ins> copies = sequence_copies(fn, target.block->params, target.args);
  target.args.clear();
  if (copies.empty()) return;
  // A copy ahead of a switch could overwrite the switched value, even if the switch has one target.
  if (pred.jump.op == JumpOp::Jump) pred.ins.insert(pred.ins.end(), copies.begin(), copies.end());
  else if (incoming[target.block->id] == 1)
    target.block->ins.insert(target.block->ins.begin(), copies.begin(), copies.end());
  else {
    Builder builder(fn);
    Block *split = builder.new_block(target.block->name);
    builder.switch_to_block(split);
    for (const Ins &copy : copies) builder.place(copy);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{target.block}}});
    target.block = split;
  }
}

} // namespace

void build_tac(Function &fn) {
  remove_unreachable_blocks(fn);
  if (fn.blocks.empty()) return;
  const std::vector<u32> incoming = count_incoming_edges(fn);
  // Iterate over a copy, since adding a block invalidates iterators into fn.blocks.
  const std::vector<Block *> blocks = fn.blocks;
  for (Block *block : blocks)
    for (BlockCall &target : block->jump.successors()) place_copies(fn, *block, target, incoming);
  // Clear parameters only after placing every copy, since each incoming edge needs its target's parameters.
  for (Block *block : blocks) {
    if (block != fn.start()) block->params.clear();
    std::erase_if(block->ins, [](const Ins &ins) { return ins.op.op == Op::Nop; });
  }
}

} // namespace pepp::tc::ssa
