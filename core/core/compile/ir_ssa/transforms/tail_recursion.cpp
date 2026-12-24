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

#include "core/compile/ir_ssa/transforms/tail_recursion.hpp"
#include <algorithm>
#include <iterator>
#include <span>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/call_graph.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include "core/compile/ir_ssa/traversal.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns true if a recursive call can reuse the frame, ignoring escaping locals.
bool allows_frame_reuse(const Function &fn) {
  const auto is_byval = [](const AbiParam &param) { return param.purpose == ArgumentPurpose::StructArgument; };
  return !fn.signature.variadic && fn.linkage != Linkage::Common && !fn.signature.result.aggregate &&
         std::ranges::none_of(fn.signature.params, is_byval) && has_only_static_allocs(fn);
}

// Returns true if the address of any local escapes. Callers must pass a function with only static allocs.
bool has_escaping_local(const Function &fn, const c::DataLayout &layout) {
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  return std::ranges::any_of(
      fn.start()->ins, [&](const Ins &ins) { return ins.op.op == Op::Alloc && aliases.escapes({ins.to.tmp_id(), 0}); });
}

// Returns the last instruction other than a nop, or null if there is none.
template <typename Instruction> Instruction *last_instruction(std::span<Instruction> instructions) {
  std::size_t size = instructions.size();
  while (size != 0 && instructions[size - 1].op.op == Op::Nop) --size;
  return size != 0 ? &instructions[size - 1] : nullptr;
}

// Returns true if the block's jump returns the value, directly or through jumps to empty blocks.
bool returns_value(const Function &fn, const Block &block, Ref value) {
  const Jump *jump = &block.jump;
  // Empty blocks can form a cycle, so follow no more jumps than the function has blocks.
  for (std::size_t followed = 0; followed < fn.blocks.size() && jump->op == JumpOp::Jump; ++followed) {
    const BlockCall &target = jump->targets.front();
    if (!has_only_nops(*target.block)) return false;
    // Inside the target, its parameter replaces a value passed as an argument.
    const auto passed = std::ranges::find(target.args, value);
    if (passed != target.args.end()) value = Ref::tmp(target.block->params[passed - target.args.begin()]);
    jump = &target.block->jump;
  }
  return jump->op == JumpOp::Ret && jump->arg == value;
}

// Returns true if the block ends by calling the function itself and returning the result unchanged.
bool has_tail_call(const Function &fn, const Block &block) {
  const Ins *call = last_instruction(std::span{block.ins});
  return call && callee_symbol(fn, *call) == fn.name &&
         same_signature(fn.calls[call->args[1].index].signature, fn.signature) && returns_value(fn, block, call->to);
}

// Returns the blocks whose tail calls can become jumps.
std::vector<Block *> find_tail_call_blocks(const Function &fn, const c::DataLayout &layout) {
  std::vector<Block *> ret;
  if (!allows_frame_reuse(fn)) return ret;
  std::ranges::copy_if(fn.blocks, std::back_inserter(ret),
                       [&](const Block *block) { return has_tail_call(fn, *block); });
  // Alias analysis is costly and few functions call themselves, so run it only after finding a tail call.
  if (!ret.empty() && has_escaping_local(fn, layout)) ret.clear();
  return ret;
}

// Returns a loop header placed second, holding the start block's parameters, jump and non-alloc instructions. In their
// place, the start block takes fresh parameters and jumps there with them.
Block *insert_header(Function &fn) {
  Builder builder(fn);
  Block &start = *fn.start();
  Block *header = builder.new_block(start.name);
  header->params = std::exchange(start.params, {});
  std::vector<Ref> args;
  for (const TmpID param : header->params) {
    const Tmp tmp = fn.tmps[param.value];
    args.push_back(builder.append_block_param(&start, tmp.cls, tmp.name));
  }
  const auto non_allocs =
      std::ranges::stable_partition(start.ins, [](const Ins &ins) { return ins.op.op == Op::Alloc; });
  header->ins.assign(non_allocs.begin(), non_allocs.end());
  start.ins.erase(non_allocs.begin(), non_allocs.end());
  header->jump =
      std::exchange(start.jump, {.op = JumpOp::Jump, .targets = {{.block = header, .args = std::move(args)}}});
  fn.blocks.insert(fn.blocks.begin() + 1, header);
  renumber_blocks(fn);
  return header;
}

// Ends the block by passing the tail call's arguments to the header, and overwrites the call with a nop. Callers must
// pass a block with a tail call.
void jump_to_header(const Function &fn, Block &block, Block *header) {
  Ins &call = *last_instruction(std::span{block.ins});
  const std::span<const Ref> args = fn.calls[call.args[1].index].args;
  block.jump = {.op = JumpOp::Jump, .targets = {{.block = header, .args = {args.begin(), args.end()}}}};
  call = nop;
}

} // namespace

void eliminate_tail_recursion(Function &fn, const Module &module, PassContext &context) {
  const std::vector<Block *> tail_call_blocks = find_tail_call_blocks(fn, module.layout);
  if (!tail_call_blocks.empty()) {
    const Block *start = fn.start();
    Block *header = insert_header(fn);
    // A tail call in the start block moved to the header.
    for (Block *block : tail_call_blocks) jump_to_header(fn, block == start ? *header : *block, header);
    remove_unreachable_blocks(fn);
  }
  context.count(fn, TailRecursionCounter::TailCallsEliminated, tail_call_blocks.size());
}

} // namespace pepp::tc::ssa
