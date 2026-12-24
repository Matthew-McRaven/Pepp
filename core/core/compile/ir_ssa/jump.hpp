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
#include <span>
#include <string_view>
#include <vector>
#include "core/compile/ir_ssa/ins.hpp"
#include "core/compile/ir_ssa/ref.hpp"
#include "core/compile/ir_ssa/value_class.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

struct Block;

// How a block ends. None marks a block with no jump yet.
enum class JumpOp : u8 { None, Ret, Jump, Brif, Switch, Trap };

struct JumpInfo {
  JumpOp op;
  std::string_view name;
  // How many leading entries of Jump::targets the jump uses.
  u8 target_count;
  // True if the jump has a case value for each target after the first target_count.
  bool has_cases = false;
};

const JumpInfo &jump_info(JumpOp op) noexcept;
// Returns the jump with the given name, or nullopt if there is none.
std::optional<JumpOp> find_jump_op(std::string_view name) noexcept;

// One target of a jump.
struct BlockCall {
  Block *block = nullptr;
  // Arguments for the parameters of the block, in the order of Block::params.
  std::vector<Ref> args;

  bool operator==(const BlockCall &) const = default;
};

// The jump that ends a block.
struct Jump {
  JumpOp op = JumpOp::None;
  // A Brif's condition or left compared operand, a Ret's returned value, or a Switch's tested value.
  Ref arg;
  // JumpOp::Jump goes to the first target. JumpOp::Brif goes to the first if arg is nonzero, otherwise to the second.
  // With a comparison, its result replaces the nonzero test. JumpOp::Switch goes to targets[i + 1] if arg equals
  // case_values[i], otherwise to the first target.
  std::vector<BlockCall> targets;
  // The case values of a Switch. Each is compared in the width of the class of arg.
  std::vector<i64> case_values;
  // A Brif's cmp, allowed only in TAC. Nop for a jump without one.
  Operation comparison = Op::Nop;
  // Null without a comparison.
  Ref rhs;

  bool has_comparison() const noexcept { return comparison.op != Op::Nop; }
  // Returns the comparison as an Ins with a null `to`. Its class is I16, not None, since the jump reads the value.
  Ins comparison_ins() const noexcept { return {comparison, ValueClass::I16, {}, {arg, rhs}}; }
  std::span<const BlockCall> successors() const noexcept;
  std::span<BlockCall> successors() noexcept;
  bool operator==(const Jump &) const = default;
};

// Returns the target taken by a brif or switch on the value. Compares in the width of the value class. Throws
// std::logic_error for any other jump.
const BlockCall &taken_target(const Jump &jump, u64 value, ValueClass cls);

// Replaces a brif or switch by a jump to the target taken on the value.
void fold_jump(Jump &jump, u64 value, ValueClass cls);

} // namespace pepp::tc::ssa
