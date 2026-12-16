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
#include <expected>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

// Returns the floating constant converted by an explicit cast, looking through parentheses, or null if the conversion
// is not an explicit cast of a floating constant (C23 6.6p8, 6.5.1p5).
const FloatConstant *cast_floating_constant(const Conversion &conversion) noexcept;

// Evaluate a typed expression as an integer constant expression (C23 6.6p3, p4, p8). Evaluation skips the operand of a
// conditional that its condition does not select, and the right operand of an '&&' or '||' that the left operand
// decides. A cast truncates a floating constant that is its immediate operand (C23 6.6p8). Any other floating operand
// is NotConstant, which reports an operand that is not an integer constant. ConstantTooWide reports an integer type
// wider than 64 bits. ConstantOverflow, ConstantDivisionByZero and ConstantShiftOutOfRange report an operation with no
// value.
std::expected<IntegerValue, ParseError> evaluate_integer_constant(const Expression &expression);

// Returns the operand of a conditional that it evaluates, given the value of its condition (C23 6.5.15p5).
const Expression &evaluated_operand(const ConditionalExpression &conditional, const IntegerValue &condition) noexcept;

// Returns true if the expression is 'nullptr', an integer constant expression with the value 0, or such an expression
// cast to void * (C23 6.3.2.3p3). Parentheses around the expression are allowed.
bool is_null_pointer_constant(const Expression &expression);

} // namespace pepp::tc::c
