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

#include "core/compile/ir_ssa/ins.hpp"

namespace pepp::tc::ssa {

// A Load with a data type always widens.
bool is_extending(const Ins &load);

// Returns the operation converting a value of the class to the load's result. Callers must pass an integer class for an
// extending load, and otherwise a class as wide as the result.
Operation load_replacement(const Ins &load, ValueClass cls);

} // namespace pepp::tc::ssa
