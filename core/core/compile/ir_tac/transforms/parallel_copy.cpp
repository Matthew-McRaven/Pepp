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

#include "core/compile/ir_tac/transforms/parallel_copy.hpp"
#include <algorithm>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/builder.hpp"

namespace pepp::tc::tac {
namespace {

// Omits copies of a temporary to itself.
std::vector<Ins> collect_copies(const Function &fn, std::span<const TmpID> params, std::span<const Ref> args) {
  std::vector<Ins> ret;
  for (std::size_t i = 0; i < params.size(); ++i) {
    const Ref to = Ref::tmp(params[i]);
    if (args[i] != to) ret.push_back({Opcode::Copy, fn.tmps[params[i].value].cls, to, {args[i]}});
  }
  return ret;
}

// Redirects the pending reads of an operand to a scratch, and returns the copy filling the scratch.
Ins copy_to_scratch(std::span<Ins> pending, Ref operand, ValueClass cls, Ref scratch) {
  for (Ins &copy : pending)
    if (copy.args[0] == operand) copy.args[0] = scratch;
  return {Opcode::Copy, cls, scratch, {operand}};
}

// Inserts copies on an edge, given count_incoming_edges() of the function before any insertion.
void insert_edge_copies(Function &fn, Block &pred, BlockCall &successor, std::span<const u32> incoming,
                        std::span<const Ins> copies) {
  if (copies.empty()) return;
  // A copy ahead of a switch could overwrite the switched value, even if the switch has one successor.
  if (pred.terminator.op == TerminatorOp::Jump) pred.ins.insert(pred.ins.end(), copies.begin(), copies.end());
  else if (incoming[successor.block->id] == 1)
    successor.block->ins.insert(successor.block->ins.begin(), copies.begin(), copies.end());
  else {
    Builder builder(fn);
    Block *split = fn.new_block(successor.block->name);
    builder.switch_to_block(split);
    builder.set_current_location(pred.terminator.location);
    for (const Ins &copy : copies) builder.append_instruction(copy);
    builder.set_jump(successor.block);
    successor.block = split;
  }
}

} // namespace

std::vector<Ins> sequence_copies(std::vector<Ins> pending, const std::function<Ref(ValueClass)> &scratch_for) {
  std::vector<Ins> ret;
  const auto is_blocked = [&](const Ins &copy) {
    return std::ranges::contains(pending, copy.to, [](const Ins &other) { return other.args[0]; });
  };
  while (!pending.empty()) {
    const auto ready = std::ranges::find_if_not(pending, is_blocked);
    if (ready != pending.end()) {
      ret.push_back(*ready);
      pending.erase(ready);
    } else {
      // Every pending copy is on a cycle, so break one.
      const Ins blocked = pending.front();
      ret.push_back(copy_to_scratch(pending, blocked.to, blocked.cls, scratch_for(blocked.cls)));
    }
  }
  return ret;
}

std::vector<Ins> sequence_copies(Function &fn, std::span<const TmpID> params, std::span<const Ref> args) {
  return sequence_copies(collect_copies(fn, params, args), [&](ValueClass cls) { return fn.new_tmp(cls); });
}

void replace_block_params(Function &fn,
                          const std::function<std::vector<Ins>(const Block &pred, const BlockCall &)> &copies_for) {
  if (fn.blocks.empty()) return;
  const std::vector<u32> incoming = count_incoming_edges(fn);
  // Iterate over a copy, since adding a block invalidates iterators into fn.blocks.
  const std::vector<Block *> blocks = fn.blocks;
  for (Block *block : blocks)
    for (BlockCall &successor : block->terminator.successors) {
      insert_edge_copies(fn, *block, successor, incoming, copies_for(*block, successor));
      successor.args.clear();
    }
  // Clear parameters only after inserting every copy, since each incoming edge needs its successor's parameters.
  for (Block *block : blocks)
    if (block != fn.entry()) block->params.clear();
}

} // namespace pepp::tc::tac
