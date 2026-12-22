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

#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// Points each jump target past empty blocks, since every trip through a block holding only a `jump` costs a branch. For
// example, `jump ^a` becomes `jump ^b` if ^a holds only `jump ^b`. Then turns each `brif` or `switch` with only one
// distinct target into a `jump`, and removes unreachable blocks. The function must pass verify() and be in TAC.
//
// A cycle of empty blocks becomes one block that jumps to itself. Makes one pass, so a block stays if it becomes empty
// only when its `brif` or `switch` turns into a `jump`.
void simplify_jumps(Function &fn);

} // namespace pepp::tc::ssa
