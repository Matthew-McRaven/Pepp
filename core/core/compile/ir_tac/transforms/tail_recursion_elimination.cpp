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

#include "core/compile/ir_tac/transforms/tail_recursion_elimination.hpp"
#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/analysis/alias_analysis.hpp"
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/call_graph.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/transforms/remove_unreachable_blocks.hpp"
#include "core/compile/ir_tac/traversal.hpp"

namespace pepp::tc::tac {
namespace {

// Returns true if a recursive call can reuse the frame, ignoring escaping locals.
bool allows_frame_reuse(const Function &fn) {
  return !fn.signature.variadic && fn.linkage != Linkage::Common && !fn.signature.result.aggregate &&
         std::ranges::none_of(fn.signature.params, &AbiParam::is_byval) && has_only_static_allocs(fn);
}

// Callers must pass a function with only static allocs.
bool has_escaping_local(const Function &fn, const DataLayout &layout) {
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  return std::ranges::any_of(fn.entry()->ins, [&](const Ins &ins) {
    return ins.op.opcode == Opcode::Alloc && aliases.escapes({ins.to.tmp_id(), 0});
  });
}

// Returns the last instruction other than a nop, or null if there is none.
template <typename Instruction> Instruction *last_instruction(std::span<Instruction> instructions) {
  std::size_t size = instructions.size();
  while (size != 0 && instructions[size - 1].op.opcode == Opcode::Nop) --size;
  return size != 0 ? &instructions[size - 1] : nullptr;
}

// Returns the last instruction other than a nop before a later one, or null if there is none.
template <typename Instruction>
Instruction *previous_instruction(std::span<Instruction> instructions, Instruction *later) {
  return last_instruction(instructions.first(later - instructions.data()));
}

// Returns true if the block's terminator returns the value, directly or through jumps to empty blocks.
bool returns_value(const Function &fn, const Block &block, Ref value) {
  const Terminator *terminator = &block.terminator;
  // Empty blocks can form a cycle, so follow no more jumps than the function has blocks.
  for (std::size_t followed = 0; followed < fn.blocks.size() && terminator->op == TerminatorOp::Jump; ++followed) {
    const BlockCall &successor = terminator->successors.front();
    if (!has_only_nops(*successor.block)) return false;
    // Inside the successor, its parameter replaces a value passed as an argument.
    const auto passed = std::ranges::find(successor.args, value);
    if (passed != successor.args.end()) value = Ref::tmp(successor.block->params[passed - successor.args.begin()]);
    terminator = &successor.block->terminator;
  }
  return terminator->op == TerminatorOp::Ret && terminator->arg == value;
}

// Returns true for a recursive call whose signature matches the function's.
bool is_self_call(const Function &fn, const Ins &ins) {
  return callee_symbol(fn, ins) == fn.name && same_signature(call_site(fn, ins).signature, fn.signature);
}

// Returns true if a loop may combine the operands from the outermost call inward, starting at an identity.
bool can_accumulate(const Ins &ins) {
  const OpcodeInfo &info = opcode_info(ins.op.opcode);
  // mul is associative too, since signed overflow wraps. OpcodeInfo leaves its associative flag unset for gvn.
  return is_integer(ins.cls) && info.commutative && info.identity && (info.associative || ins.op.opcode == Opcode::Mul);
}

// Returns the opcode accumulating a recursive call's result, Nop for a tail call, and nullopt for neither.
std::optional<Opcode> recursive_call_opcode(const Function &fn, const Block &block) {
  const Ins *last = last_instruction(std::span{block.ins});
  if (!last || !returns_value(fn, block, last->to)) return std::nullopt;
  else if (is_self_call(fn, *last)) return Opcode::Nop;
  else if (!can_accumulate(*last)) return std::nullopt;
  const Ins *call = previous_instruction(std::span{block.ins}, last);
  const bool accumulates = call && is_self_call(fn, *call) && std::ranges::count(last->args, call->to) == 1;
  return accumulates ? std::optional{last->op.opcode} : std::nullopt;
}

// A block whose recursive call can become a jump to the header.
struct RecursiveCallBlock {
  Block *block = nullptr;
  // The opcode accumulating the call's result, or Nop for a tail call.
  Opcode opcode = Opcode::Nop;
};

struct RecursiveCallBlocks {
  std::vector<RecursiveCallBlock> blocks;
  // Shared by every accumulating block. Nop if no block accumulates.
  Opcode accumulator_opcode = Opcode::Nop;
};

// Returns the blocks whose recursive calls can become jumps. Takes the opcode from the first accumulating block.
RecursiveCallBlocks find_recursive_call_blocks(const Function &fn, const DataLayout &layout) {
  RecursiveCallBlocks ret;
  if (!allows_frame_reuse(fn)) return ret;
  for (Block *block : fn.blocks) {
    const std::optional<Opcode> opcode = recursive_call_opcode(fn, *block);
    if (!opcode) continue;
    else if (ret.accumulator_opcode == Opcode::Nop) ret.accumulator_opcode = *opcode;
    if (*opcode == Opcode::Nop || *opcode == ret.accumulator_opcode) ret.blocks.push_back({block, *opcode});
  }
  // Alias analysis is costly, so run it only after finding a recursive call.
  if (!ret.blocks.empty() && has_escaping_local(fn, layout)) ret = {};
  return ret;
}

// Moves the entry block's parameters, terminator and non-alloc instructions into a new second block, and returns it.
// The entry block takes fresh parameters and jumps there with them.
Block *insert_header(Function &fn) {
  Builder builder(fn);
  Block &entry = *fn.entry();
  Block *header = fn.new_block(entry.name);
  header->params = std::exchange(entry.params, {});
  std::vector<Ref> args;
  for (const TmpID param : header->params) {
    const Tmp tmp = fn.tmps[param.value];
    args.push_back(builder.append_block_param(&entry, tmp.cls, tmp.name));
  }
  const auto non_allocs =
      std::ranges::stable_partition(entry.ins, [](const Ins &ins) { return ins.op.opcode == Opcode::Alloc; });
  header->ins.assign(non_allocs.begin(), non_allocs.end());
  entry.ins.erase(non_allocs.begin(), non_allocs.end());
  header->terminator = std::exchange(
      entry.terminator, {.op = TerminatorOp::Jump, .successors = {{.block = header, .args = std::move(args)}}});
  fn.blocks.insert(fn.blocks.begin() + 1, header);
  renumber_blocks(fn);
  return header;
}

// Replaces the block's recursive call by a jump to the header, passing any accumulator's next value.
void jump_to_header(const Function &fn, Block &block, Opcode opcode, Block *header, Ref accumulator) {
  Ins *call = last_instruction(std::span{block.ins});
  Ref next_accumulator = accumulator;
  if (opcode != Opcode::Nop) {
    Ins &accumulating = *call;
    call = previous_instruction(std::span{block.ins}, call);
    std::ranges::replace(accumulating.args, call->to, accumulator);
    next_accumulator = accumulating.to;
  }
  const std::span<const Ref> args = call_site(fn, *call).args;
  std::vector<Ref> jump_args(args.begin(), args.end());
  if (next_accumulator) jump_args.push_back(next_accumulator);
  block.terminator = {.op = TerminatorOp::Jump,
                      .successors = {{.block = header, .args = std::move(jump_args)}},
                      .location = call->location()};
  *call = nop;
}

// Combines the accumulator with the value of every ret.
void accumulate_returns(Function &fn, Opcode opcode, Ref accumulator) {
  Builder builder(fn);
  const ValueClass cls = class_of(fn, accumulator);
  for (Block *block : fn.blocks)
    if (block->terminator.op == TerminatorOp::Ret) {
      builder.switch_to_block(block);
      block->terminator.arg = builder.append_instruction(Operation{opcode}, cls, {accumulator, block->terminator.arg});
    }
}

} // namespace

void tail_recursion_elimination(Function &fn, const Module &module, PassContext &context) {
  const auto [blocks, accumulator_opcode] = find_recursive_call_blocks(fn, module.subtarget.layout);
  if (!blocks.empty()) {
    Block *entry = fn.entry();
    Block *header = insert_header(fn);
    Ref accumulator;
    if (accumulator_opcode != Opcode::Nop) {
      Builder builder(fn);
      accumulator =
          builder.append_block_param(header, *promoted_class(fn.signature.result.type, module.subtarget.layout));
      builder.append_argument(entry, 0, fn.get_con(Con{*opcode_info(accumulator_opcode).identity}));
    }
    // insert_header() moved any recursive call in the entry block into the header.
    for (const auto &[block, opcode] : blocks)
      jump_to_header(fn, block == entry ? *header : *block, opcode, header, accumulator);
    remove_unreachable_blocks(fn);
    if (accumulator_opcode != Opcode::Nop) accumulate_returns(fn, accumulator_opcode, accumulator);
  }
  context.count(fn, TailRecursionEliminationCounter::TailCallsEliminated, blocks.size());
  context.count(fn, TailRecursionEliminationCounter::AccumulatorsAdded, accumulator_opcode != Opcode::Nop);
}

} // namespace pepp::tc::tac
