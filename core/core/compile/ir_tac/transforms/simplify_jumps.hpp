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

#include "core/compile/ir_tac/function.hpp"

namespace pepp::tc::tac {

// Points successors past empty blocks, turns each `brif` or `switch` with one distinct successor into a `jump`, and
// removes unreachable blocks, after QBE's simpljmp. Makes one pass, so a block that becomes empty only when its `brif`
// or `switch` turns into a `jump` stays.
void simplify_jumps(Function &fn);

} // namespace pepp::tc::tac
