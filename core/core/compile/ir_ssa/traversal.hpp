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
#pragma once

#include <algorithm>
#include <span>
#include <variant>
#include "core/compile/ir_ssa/data.hpp"
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// Call f on each of the instruction's operands, left to right, including null Refs. For a call site, calls f on each
// argument instead of the site's Ref. Each Call Ref must be valid per Function::is_valid(). With a non-const
// instruction, f may replace the operands, call arguments included.
template <typename Instruction, typename F> void for_each_operand(const Function &fn, Instruction &ins, F &&f) {
  for (auto &arg : ins.args) {
    if (arg.kind == RefKind::Call)
      // Declared like the operand, so it is const for a const instruction.
      for (decltype(arg) passed : fn.calls[arg.index].args) f(passed);
    else f(arg);
  }
}

// Call f on each non-null operand of the jump. for_each_use() also visits the arguments of the targets.
template <typename Terminator, typename F> void for_each_operand(Terminator &jump, F &&f) {
  for (auto *operand : {&jump.arg, &jump.rhs})
    if (*operand) f(*operand);
}

// Call f on each non-null operand of the jump and on each argument of its targets.
template <typename Terminator, typename F> void for_each_use(Terminator &jump, F &&f) {
  for_each_operand(jump, f);
  for (auto &target : jump.successors())
    for (auto &arg : target.args) f(arg);
}

// Call f on each use in the block, and on the null operands of its instructions.
template <typename BasicBlock, typename F> void for_each_use(const Function &fn, BasicBlock &block, F &&f) {
  for (auto &ins : block.ins) for_each_operand(fn, ins, f);
  for_each_use(block.jump, f);
}

// Calls f on the symbol of each address in the data definitions.
template <typename F> void for_each_address_use(std::span<const DataDefinition> data, F &&f) {
  for (const DataDefinition &definition : data)
    for (const DataItem &item : definition.items)
      if (const auto *value = std::get_if<DataValue>(&item))
        if (const auto *address = std::get_if<SymbolAddress>(&value->value.value)) f(address->symbol);
}

// Returns true if the alloc has a non-negative constant size and runs once per call.
inline bool is_static_alloc(const Function &fn, const Block &block, const Ins &ins) {
  const auto size = integer_constant(fn, ins.args[0]);
  // No jump targets the start block, so its instructions run once per call.
  return &block == fn.start() && size && *size >= 0;
}

inline bool has_only_static_allocs(const Function &fn) {
  return std::ranges::all_of(fn.blocks, [&](const Block *block) {
    return std::ranges::all_of(block->ins, [&](const Ins &ins) {
      return ins.op.op != Op::Alloc || is_static_alloc(fn, *block, ins);
    });
  });
}

} // namespace pepp::tc::ssa
