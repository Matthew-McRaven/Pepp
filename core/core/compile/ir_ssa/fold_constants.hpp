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

#include <optional>
#include "core/compile/ir_ssa/constant.hpp"
#include "core/compile/ir_ssa/operation.hpp"
#include "core/compile/ir_ssa/value_class.hpp"

namespace pepp::tc::ssa {

// Sign-extends the result from the class's width. Returns nullopt for undef, a floating-point operand or class, an
// operation that may trap, or a non-constant result (e.g., a sum of addresses). Callers must pass zero as a unary
// operation's second operand.
std::optional<Con> fold_constants(const Operation &operation, ValueClass cls, const Con &lhs, const Con &rhs);

} // namespace pepp::tc::ssa
