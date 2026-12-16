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
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

// Why an expression cannot serve as a constant.
enum class ConstantErrorCode { NotConstant, NotConstantInitializer, DivisionByZero, Overflow, ShiftOutOfRange };

// The error from a rejected constant expression, located at the offending operand or operation.
struct ConstantError {
  ConstantErrorCode code;
  SourceSite site;
};

// Returns an error with the code, located at the expression.
std::unexpected<ConstantError> constant_error(ConstantErrorCode code, const Expression &expression);

// Evaluate a typed expression as an integer constant expression (C23 6.6p3, p4, p8). Skip the unselected operand of a
// conditional, and the right operand of an '&&' or '||' if the left operand decides the result. A cast truncates an
// immediate floating constant operand (C23 6.6p8). Return NotConstant for any other operand that is not an integer
// constant, including a floating operand. Return Overflow, DivisionByZero or ShiftOutOfRange for an operation with no
// value.
std::expected<IntegerValue, ConstantError> evaluate_integer_constant(const Expression &expression);

// Returns the operand of a conditional that it evaluates, given the value of its condition (C23 6.5.15p5).
const Expression &evaluated_operand(const ConditionalExpression &conditional, const IntegerValue &condition) noexcept;

// Returns true if the expression is 'nullptr', an integer constant expression with the value 0, or such an expression
// cast to void * (C23 6.3.2.3p3). Parentheses around the expression are allowed.
bool is_null_pointer_constant(const Expression &expression);

} // namespace pepp::tc::c
