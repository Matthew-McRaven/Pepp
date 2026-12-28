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

#include <functional>
#include <vector>
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/function.hpp"

namespace pepp::tc::backend {

// Returns the order to place the blocks. Moves a loop's test from its top to its bottom if that may save an
// unconditional branch in each iteration, as LLVM's MachineBlockPlacement does. A predicate is legal if the target can
// branch when it holds.
std::vector<const tac::Block *> rotate_loops(const tac::Function &fn, const tac::LoopInfo &loops,
                                             const std::function<bool(tac::Predicate)> &is_predicate_legal);

} // namespace pepp::tc::backend
