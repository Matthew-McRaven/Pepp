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

// Sorts the blocks into reverse postorder, so that more jumps reach the next block and need no branch. Visits the
// targets of each jump from the smallest loop weight to the largest, so the target with the largest weight tends to
// follow the jump. Among equal weights, the first target tends to follow it (e.g., the then arm of an `if`). Removes
// unreachable blocks and renumbers Block::id. The function must pass verify() and be in TAC.
void place_blocks(Function &fn);

} // namespace pepp::tc::ssa
