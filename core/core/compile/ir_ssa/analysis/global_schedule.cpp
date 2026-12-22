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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_ssa/analysis/global_schedule.hpp"
#include <algorithm>
#include <ranges>
#include <stdexcept>
#include "core/compile/ir_ssa/code_motion.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/macros.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns flags indexed by TmpID. A flag is true for a parameter of the start block, and if a jump or a non-removable
// instruction reads the temporary, directly or through other instructions and parameters. Parameters that only pass
// values to each other stay false.
std::vector<bool> find_used(const Function &fn, const ControlFlowGraph &cfg, const UseDefLists &lists) {
  std::vector<bool> used(fn.tmps.size());
  std::vector<TmpID> work;
  const auto mark_used = [&](Ref ref) {
    if (ref.is_tmp() && !used[ref.index]) {
      used[ref.index] = true;
      work.push_back(ref.tmp_id());
    }
  };
  if (const Block *start = fn.start())
    for (const TmpID param : start->params) mark_used(Ref::tmp(param));
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins)
      if (!is_removable(ins)) for_each_operand(fn, ins, mark_used);
    mark_used(block->jump.arg);
  }
  while (!work.empty()) {
    const TmpID tmp = work.back();
    work.pop_back();
    if (const Ins *ins = lists.def_ins(tmp)) for_each_operand(fn, *ins, mark_used);
    else if (const Block *block = lists.def_block(tmp)) {
      const auto index = std::ranges::find(block->params, tmp) - block->params.begin();
      for (const Block *pred : cfg.preds(block))
        for (const BlockCall &target : pred->jump.successors())
          if (target.block == block) mark_used(target.args.at(index));
    }
  }
  return used;
}

// The early schedule, which places each unpinned instruction in the earliest block dominated by its operands'
// definitions.
struct EarlyScheduler {
  const Function &fn;
  const DominatorTree &dominators;
  const UseDefLists &lists;
  // Indexed by TmpID. Null until scheduled.
  std::vector<Block *> blocks;
  // Indexed by TmpID. True once schedule() enters the temporary, to detect a cycle.
  std::vector<bool> visited;

  // Returns the defining block of a parameter or pinned instruction. For any other instruction, returns the operand
  // block deepest in the dominator tree, or the start block if no operand is a temporary.
  Block *schedule(TmpID tmp) {
    if (blocks[tmp.value]) return blocks[tmp.value];
    else if (visited[tmp.value]) throw std::logic_error("global_schedule: a definition depends on its own result");
    visited[tmp.value] = true;
    const Block *def_block = lists.def_block(tmp);
    if (!def_block) throw std::logic_error("global_schedule: an operand has no definition");
    Block *block = fn.blocks[def_block->id];
    const Ins *ins = lists.def_ins(tmp);
    if (!ins) return blocks[tmp.value] = block;
    Block *deepest = fn.start();
    for_each_operand(fn, *ins, [&](Ref arg) {
      if (!arg.is_tmp()) return;
      Block *operand_block = schedule(arg.tmp_id());
      if (dominators.dominates(deepest, operand_block)) deepest = operand_block;
      else if (!dominators.dominates(operand_block, deepest))
        throw std::logic_error("global_schedule: operands are defined on separate branches");
    });
    return blocks[tmp.value] = is_pinned(fn, *ins) ? block : deepest;
  }
};

// The late schedule, which moves each used, unpinned instruction from its earliest block toward its uses.
struct LateScheduler {
  const Function &fn;
  const DominatorTree &dominators;
  const LoopInfo &loops;
  const UseDefLists &lists;
  // Indexed by TmpID.
  const std::vector<bool> used;
  const std::vector<Block *> &early_blocks;
  // Indexed by TmpID. Null until scheduled, and for a removed definition.
  std::vector<Block *> &blocks;

  // Stores and returns the block chosen for the temporary's definition. Returns null for an unused parameter or
  // removable instruction.
  Block *schedule(TmpID tmp) {
    if (blocks[tmp.value]) return blocks[tmp.value];
    const Ins *ins = lists.def_ins(tmp);
    if (!used[tmp.value] && (!ins || is_removable(*ins))) return nullptr;
    // EarlyScheduler leaves a parameter or pinned instruction in its defining block.
    else if (!ins || is_pinned(fn, *ins)) return blocks[tmp.value] = early_blocks[tmp.value];
    Block *latest = nullptr;
    for (const Use &use : lists.uses(tmp))
      latest = dominators.find_nearest_common_dominator(latest, use_block(tmp, use));
    return blocks[tmp.value] = best_block(early_blocks[tmp.value], latest);
  }

  // Returns the block that reads the temporary at the use, or null if the pass removes the reader. Schedules a reader
  // with a result first.
  Block *use_block(TmpID tmp, const Use &use) {
    Block *block = fn.blocks[use.site.block->id];
    switch (use.kind) {
    case UseKind::Ins: {
      // Code motion keeps every instruction without a result except a nop, and a nop has no operands.
      const Ins &reader = block->ins[use.site.index];
      return reader.to ? schedule(reader.to.tmp_id()) : block;
    }
    case UseKind::Jump: return block;
    // The predecessor reads a jump argument at its end.
    case UseKind::JumpArgument: return passes_to_used_param(block->jump, tmp) ? block : nullptr;
    }
    PEPP_UNREACHABLE();
  }

  // Returns true if the jump passes the temporary to a used parameter of any target.
  bool passes_to_used_param(const Jump &jump, TmpID tmp) const {
    for (const BlockCall &target : jump.successors())
      for (std::size_t i = 0; i < target.args.size(); ++i)
        if (target.args[i] == Ref::tmp(tmp) && used[target.block->params.at(i).value]) return true;
    return false;
  }

  // Walks up the dominator tree from the nearest common dominator of the uses to the earliest block, and returns the
  // block of least loop weight. A tie goes to the block nearer the uses. Throws std::logic_error if the earliest block
  // does not dominate that common dominator.
  Block *best_block(Block *earliest, Block *latest) const {
    if (!dominators.dominates(earliest, latest))
      throw std::logic_error("global_schedule: the operands of a definition do not dominate its uses");
    Block *best = latest;
    for (Block *block = latest; block != earliest;) {
      block = dominators.idom(block);
      if (loops.loop_weight(block) < loops.loop_weight(best)) best = block;
    }
    return best;
  }
};

} // namespace

GlobalSchedule::GlobalSchedule(const Function &fn, const ControlFlowGraph &cfg, const DominatorTree &dominators,
                               const LoopInfo &loops, const UseDefLists &lists)
    : _blocks(fn.tmps.size()) {
  if (cfg.rpo.size() != fn.blocks.size())
    throw std::logic_error("global_schedule: the function has an unreachable block");
  EarlyScheduler early{fn, dominators, lists, std::vector<Block *>(fn.tmps.size()), std::vector<bool>(fn.tmps.size())};
  // Reverse postorder visits most definitions before their uses, so most calls to schedule() find the operands already
  // scheduled and recurse no further.
  for (const Block *block : cfg.rpo) {
    for (const TmpID param : block->params) early.schedule(param);
    for (const Ins &ins : block->ins)
      if (ins.to) early.schedule(ins.to.tmp_id());
  }
  LateScheduler late{fn, dominators, loops, lists, find_used(fn, cfg, lists), early.blocks, _blocks};
  // Postorder visits most uses before their definitions.
  for (const Block *block : cfg.rpo | std::views::reverse) {
    for (const Ins &ins : block->ins | std::views::reverse)
      if (ins.to) late.schedule(ins.to.tmp_id());
    for (const TmpID param : block->params) late.schedule(param);
  }
}

Block *GlobalSchedule::block_of(TmpID tmp) const { return _blocks.at(tmp.value); }

} // namespace pepp::tc::ssa
