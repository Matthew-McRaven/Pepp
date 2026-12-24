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

// Splits each `switch` into the fewest tests and chains them, after LLVM's LowerSwitch. A test is a `brif cmp.eq` with
// one case, or a `switch` suitable for a jump table. Drops cases that go to the default block. The function must pass
// verify() and be in TAC.
void lower_switches(Function &fn);

} // namespace pepp::tc::ssa
