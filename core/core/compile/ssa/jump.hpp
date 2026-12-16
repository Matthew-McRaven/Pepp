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

#include <array>
#include <span>
#include <string_view>
#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/ref.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

struct Block;

// How a block ends. None marks a block with no jump yet.
enum class JumpOp : u8 { None, Ret, Jmp, Jnz, Hlt };

struct JumpInfo {
  JumpOp op;
  std::string_view name;
  // How many leading entries of Jump::targets the jump uses.
  u8 target_count;
};

const JumpInfo &jump_info(JumpOp op) noexcept;

// The jump that ends a block.
struct Jump {
  JumpOp op = JumpOp::None;
  // The data type of a Ret's value (e.g., s8). Zero bits if the Ret has no value.
  DataType type;
  // The condition of a Jnz, or the value of a Ret.
  Ref arg;
  // A Jmp goes to the first block. A Jnz goes to the first if the condition is nonzero, otherwise to the second.
  std::array<Block *, 2> targets{};

  std::span<Block *const> successors() const noexcept;
};

} // namespace pepp::tc::ssa
