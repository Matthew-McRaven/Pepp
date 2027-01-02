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

#include <optional>
#include <string_view>
#include <vector>
#include "core/compile/ir_tac/ins.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

struct Block;

// How a block ends. None marks a block with no terminator yet.
enum class TerminatorOp : u8 { None, Ret, Jump, Brif, Switch, Trap };

struct TerminatorInfo {
  TerminatorOp op;
  std::string_view name;
  // The number of successors, excluding those with a case value.
  u8 successor_count;
  // True if the terminator has a case value for each successor after the first successor_count.
  bool has_cases = false;
};

const TerminatorInfo &terminator_info(TerminatorOp op) noexcept;
// Returns the TerminatorOp with the given name, or nullopt if there is none.
std::optional<TerminatorOp> find_terminator_op(std::string_view name) noexcept;

// One successor of a terminator.
struct BlockCall {
  Block *block = nullptr;
  // Arguments for the parameters of the block, in the order of Block::params.
  std::vector<Ref> args;
  bool operator==(const BlockCall &) const = default;
};

struct Terminator {
  TerminatorOp op = TerminatorOp::None;
  // A Brif's condition or left compared operand, a Ret's returned value, or a Switch's tested value.
  Ref arg;
  // A Jump goes to the first successor. A Brif goes to the first if arg is nonzero, otherwise to the second. With a
  // comparison, its result replaces the nonzero test. A Switch goes to successors[i + 1] if arg equals case_values[i],
  // otherwise to the first successor.
  std::vector<BlockCall> successors;
  // The case values of a Switch. Each is compared in the width of the class of arg.
  std::vector<i64> case_values;
  // A Brif's cmp, allowed only in out-of-SSA form. Nop for a terminator without one.
  Operation comparison = Opcode::Nop;
  // The right compared operand, or the second result register of a Ret in a machine form.
  Ref rhs;
  SourceLocationID location;

  bool has_comparison() const noexcept { return comparison.opcode != Opcode::Nop; }
  // Returns the comparison as an Ins with a null `to`. Its class is I16, not None, as the terminator reads the value.
  Ins comparison_ins() const noexcept { return {comparison, ValueClass::I16, {}, {arg, rhs}}; }
};

// Compares the value in the width of the class. Throws std::logic_error unless the terminator is a brif or switch.
const BlockCall &taken_successor(const Terminator &terminator, u64 value, ValueClass cls);

// Replaces the terminator by a jump at the same location.
void replace_with_jump(Terminator &terminator, BlockCall successor);

// Replaces a brif or switch by a jump to the successor taken on the value.
void fold_terminator(Terminator &terminator, u64 value, ValueClass cls);

} // namespace pepp::tc::tac
