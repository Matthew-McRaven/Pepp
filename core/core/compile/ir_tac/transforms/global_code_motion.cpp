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

#include "core/compile/ir_tac/transforms/global_code_motion.hpp"
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/global_schedule.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/code_motion.hpp"
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::tac {
namespace {

// Returns a bit set indexed by TmpID, marking each temporary needed by a terminator or a non-removable instruction.
bts::DynamicBitset find_used(const Function &fn, const ControlFlowGraph &cfg, const UseDefLists &lists) {
  bts::DynamicBitset used(fn.tmps.size());
  std::vector<TmpID> work;
  const auto mark_used = [&](Ref ref) {
    if (ref.is_tmp() && !used.test(ref.index)) {
      used.set(ref.index);
      work.push_back(ref.tmp_id());
    }
  };
  if (const Block *entry = fn.entry())
    for (const TmpID param : entry->params) mark_used(Ref::tmp(param));
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins)
      if (!is_removable(ins)) for_each_operand(fn, ins, mark_used);
    mark_used(block->terminator.arg);
  }
  // Indexed by TmpID. The position of each block parameter in its block.
  std::vector<u32> param_indexes(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (u32 i = 0; i < block->params.size(); ++i) param_indexes[block->params[i].value] = i;
  while (!work.empty()) {
    const TmpID tmp = work.back();
    work.pop_back();
    if (const Ins *ins = lists.def_ins(tmp)) for_each_operand(fn, *ins, mark_used);
    else if (const Block *block = lists.def_block(tmp))
      for (const IncomingEdge &edge : cfg.incoming_edges(block))
        mark_used(edge.incoming_value(param_indexes[tmp.value]));
  }
  return used;
}

struct RemovalCounts {
  u64 instructions = 0;
  u64 params = 0;
};

// Removes the unused parameters, their arguments, and the unused removable instructions.
RemovalCounts eliminate_dead_code(Function &fn) {
  const ControlFlowGraph cfg(fn);
  const bts::DynamicBitset used = find_used(fn, cfg, UseDefLists(fn));
  const auto is_unused = [&](TmpID tmp) { return !used.test(tmp.value); };
  // Compact the arguments before erasing any parameter, since argument i belongs to parameter i.
  for (Block *block : fn.blocks)
    for (BlockCall &successor : block->terminator.successors) {
      const std::vector<TmpID> &params = successor.block->params;
      std::size_t kept = 0;
      for (std::size_t i = 0; i < params.size(); ++i)
        if (!is_unused(params[i])) successor.args[kept++] = successor.args[i];
      successor.args.resize(kept);
    }
  RemovalCounts ret;
  for (Block *block : fn.blocks) {
    ret.params += std::erase_if(block->params, is_unused);
    ret.instructions += std::erase_if(
        block->ins, [&](const Ins &ins) { return ins.to && is_removable(ins) && is_unused(ins.to.tmp_id()); });
  }
  return ret;
}

GlobalSchedule schedule_function(const Function &fn) {
  const ControlFlowGraph cfg(fn);
  return GlobalSchedule(fn, cfg, DominatorTree(fn, cfg), LoopInfo(fn, cfg), UseDefLists(fn));
}

// Appends moved instructions to their new blocks without source locations. Also removes nops. Returns the number moved.
u64 move_instructions(Function &fn, const GlobalSchedule &schedule) {
  u64 ret = 0;
  // Indexed by Block::id.
  std::vector<std::vector<Ins>> moved_ins(fn.blocks.size());
  for (Block *block : fn.blocks) {
    std::vector<Ins> kept;
    for (Ins ins : block->ins) {
      if (ins.op.opcode == Opcode::Nop) continue;
      // An instruction without a result is absent from the schedule, so it keeps its block.
      const Block *chosen = ins.to ? schedule.block_of(ins.to.tmp_id()) : block;
      if (chosen == block) kept.push_back(ins);
      else {
        ins.set_location({});
        moved_ins[chosen->id].push_back(ins);
        ++ret;
      }
    }
    block->ins = std::move(kept);
  }
  for (Block *block : fn.blocks)
    block->ins.insert(block->ins.end(), moved_ins[block->id].begin(), moved_ins[block->id].end());
  return ret;
}

struct InsOrder {
  const Function &fn;
  const Block &block;
  // Indexed by TmpID. For a definition yet to be placed, one plus its index in the block. Otherwise zero.
  std::vector<u32> &unplaced;
  std::vector<Ins> placed;
  // One plus the index of the last pinned instruction placed.
  u32 pinned_end = 0;

  void place(u32 index) {
    const Ins &ins = block.ins[index];
    if (ins.to) unplaced[ins.to.index] = 0;
    for_each_operand(fn, ins, [&](Ref arg) {
      if (arg.is_tmp() && unplaced[arg.index]) place(unplaced[arg.index] - 1);
    });
    if (is_pinned(fn, ins)) {
      if (index < pinned_end)
        throw std::logic_error("global_code_motion: ordering a block would move one pinned instruction past another");
      pinned_end = index + 1;
    }
    placed.push_back(ins);
  }
};

// Moves each definition that follows a use up to just before its first reader. Others keep their relative order.
void order_instructions(Function &fn) {
  std::vector<u32> unplaced(fn.tmps.size());
  for (Block *block : fn.blocks) {
    const auto size = static_cast<u32>(block->ins.size());
    for (u32 i = 0; i < size; ++i)
      if (const Ref to = block->ins[i].to) unplaced[to.index] = i + 1;
    InsOrder order{fn, *block, unplaced};
    for (u32 i = 0; i < size; ++i)
      if (const Ref to = block->ins[i].to; !to || unplaced[to.index]) order.place(i);
    block->ins = std::move(order.placed);
  }
}

} // namespace

void global_code_motion(Function &fn, const Module &, PassContext &context) {
  const RemovalCounts removed = eliminate_dead_code(fn);
  const u64 moved = move_instructions(fn, schedule_function(fn));
  order_instructions(fn);
  context.count(fn, GlobalCodeMotionCounter::InstructionsMoved, moved);
  context.count(fn, GlobalCodeMotionCounter::InstructionsRemoved, removed.instructions);
  context.count(fn, GlobalCodeMotionCounter::BlockParamsRemoved, removed.params);
}

} // namespace pepp::tc::tac
