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

#include "core/compile/ir_tac/ref.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

// The memory of an automatic object in its function's stack frame.
struct StackSlot {
  tac::Ref address;
  // The start of the memory containing the object (e.g., an alloc).
  tac::Ref memory;
  // The object starts at the first multiple of this value in the memory.
  u32 alignment = 1;
};

} // namespace pepp::tc::c
