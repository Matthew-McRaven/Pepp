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

#include "core/compile/ir_tac/transforms/destruct_ssa.hpp"
#include <algorithm>
#include <vector>
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/transforms/parallel_copy.hpp"

namespace pepp::tc::tac {
namespace {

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

void move_comparisons(Function &fn) {
  const UseDefLists lists(fn);
  for (Block *block : fn.blocks) move_comparison(*block, lists);
}

void destruct_ssa(Function &fn) {
  replace_block_params(fn, [&](const Block &, const BlockCall &successor) {
    return sequence_copies(fn, successor.block->params, successor.args);
  });
  for (Block *block : fn.blocks) std::erase_if(block->ins, [](const Ins &ins) { return ins.op.opcode == Opcode::Nop; });
  move_comparisons(fn);
}

} // namespace pepp::tc::tac
