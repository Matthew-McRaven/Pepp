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
#include <algorithm>
#include <span>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"

namespace pepp::tc::ssa {
namespace {

// Clears the arguments. Adds a block to the edge if neither its source nor its successor can hold the copies.
void place_copies(Function &fn, Block &pred, BlockCall &successor, std::span<const u32> incoming) {
  const std::vector<Ins> copies = sequence_copies(fn, successor.block->params, successor.args);
  successor.args.clear();
  if (copies.empty()) return;
  // A copy ahead of a switch could overwrite the switched value, even if the switch has one successor.
  if (pred.terminator.op == TerminatorOp::Jump) pred.ins.insert(pred.ins.end(), copies.begin(), copies.end());
  else if (incoming[successor.block->id] == 1)
    successor.block->ins.insert(successor.block->ins.begin(), copies.begin(), copies.end());
  else {
    Builder builder(fn);
    Block *split = fn.new_block(successor.block->name);
    builder.switch_to_block(split);
    for (const Ins &copy : copies) builder.place(copy);
    builder.place_terminator({TerminatorOp::Jump, {}, {BlockCall{successor.block}}});
    successor.block = split;
  }
}

// Moves an integer cmp into its block's brif if the brif is the only use of the result.
void move_comparison(Block &block, const UseDefLists &lists) {
  Terminator &terminator = block.terminator;
  if (terminator.op != TerminatorOp::Brif) return;
  const auto cmp = std::ranges::find(block.ins, terminator.arg, &Ins::to);
  if (cmp == block.ins.end() || cmp->op.opcode != Opcode::Cmp || cmp->op.type().encoding == Encoding::Float) return;
  if (lists.uses(cmp->to.tmp_id()).size() != 1) return;
  terminator.comparison = cmp->op;
  terminator.arg = cmp->args[0];
  terminator.rhs = cmp->args[1];
  block.ins.erase(cmp);
}

} // namespace

void build_tac(Function &fn) {
  remove_unreachable_blocks(fn);
  if (fn.blocks.empty()) return;
  const std::vector<u32> incoming = count_incoming_edges(fn);
  // Iterate over a copy, since adding a block invalidates iterators into fn.blocks.
  const std::vector<Block *> blocks = fn.blocks;
  for (Block *block : blocks)
    for (BlockCall &successor : block->terminator.successors) place_copies(fn, *block, successor, incoming);
  // Clear parameters only after placing every copy, since each incoming edge needs its successor's parameters.
  for (Block *block : blocks) {
    if (block != fn.entry()) block->params.clear();
    std::erase_if(block->ins, [](const Ins &ins) { return ins.op.opcode == Opcode::Nop; });
  }
  const UseDefLists lists(fn);
  for (Block *block : fn.blocks) move_comparison(*block, lists);
}

} // namespace pepp::tc::ssa
