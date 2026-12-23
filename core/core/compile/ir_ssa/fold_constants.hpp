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

// Computes an operation on two constants in a value class. Returns nullopt for undef, a floating-point operand or
// class, a zero divisor, a signed division or remainder of the class's minimum value by -1, a shift count of at least
// the class's width, or any operation which evaluate() rejects. Sign-extends an integer result, or the offset of an
// address result, from the class's width. Folds an address only to add an integer to it, to subtract an integer from
// it, or to subtract from it an address of the same symbol. Callers must pass zero as the second operand of a unary
// operation.
std::optional<Con> fold_constants(const Operation &operation, ValueClass cls, const Con &lhs, const Con &rhs);

} // namespace pepp::tc::ssa
