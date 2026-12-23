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

// Turns each `switch` that is not suitable for a jump table into a chain with one `brif cmp.eq` per case, in the order
// of the cases, after LLVM's LowerSwitch. Each `switch` first loses the cases that go to its default block, even one
// that stays. The function must pass verify() and be in TAC.
void lower_switches(Function &fn);

} // namespace pepp::tc::ssa
