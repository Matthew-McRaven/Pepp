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

// Pep/10's register allocator assigns each value to a register or to memory, one instruction at a time. A jump that
// passes arguments copies values without an instruction, so the allocator cannot see the copy. To make each copy an
// instruction, rewrites the function into three-address code (TAC). For example, `jump ^loop(%x)` to a block
// `^loop(%i: i32)` becomes `%i = copy %x` and then `jump ^loop`. Afterwards only the start block has parameters. Also
// removes each `nop`.
//
// Each target of a `jump`, `brif` or `switch` is an edge. If the source block of an edge ends in `jump`, puts the
// copies of the edge at the end of that block. Otherwise, if no other edge enters the target, puts them at the top of
// the target. Otherwise puts them in a new block on the edge (e.g., for a `brif` back to the top of a loop). Removes
// unreachable blocks first. The function must pass verify().
//
// Last, moves an integer `cmp` into the `brif` of its block if the `brif` reads the result. Leaves the `cmp` in place
// if the result has another reader or writer, or a later instruction writes an operand. A backend compares where it
// branches, so a `brif` with a comparison keeps both operands live up to the jump.
void build_tac(Function &fn);

} // namespace pepp::tc::ssa
