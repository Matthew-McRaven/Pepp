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
#include "core/compile/ir_tac/ref.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// An object in the stack frame of a function.
struct StackSlot {
  // In bytes.
  u64 size;
  u32 alignment;
  // Set if the caller placed the object (e.g., an argument). Counts bytes from the stack pointer on entry.
  std::optional<u32> caller_offset = {};
};

// An address used as an instruction operand.
struct MemoryOperand {
  // A temporary, a register or a stack slot.
  Ref base;
  // In bytes.
  i64 offset;
};

} // namespace pepp::tc::tac
