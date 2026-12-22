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

#include <span>
#include <vector>
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// A jump reads all of its arguments before it writes any parameter of its target. Returns copies that have the same
// effect when run one at a time. If some copies form a cycle (e.g., a swap), saves one value in a new temporary.
// The function must pass verify(), and the arguments must come from a jump to the block with these parameters.
std::vector<Ins> sequence_copies(Function &fn, std::span<const TmpID> params, std::span<const Ref> args);

} // namespace pepp::tc::ssa
