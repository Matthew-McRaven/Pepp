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
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/floating_value.hpp"

namespace pepp::tc::c {

// Why an expression cannot serve as a constant.
enum class ConstantErrorCode {
  NotConstant,
  NotConstantInitializer,
  NotRepresentable,
  NotNullPointerConstant,
  DivisionByZero,
  Overflow,
  ShiftOutOfRange,
};

// The error from a rejected constant expression, located at the offending operand or operation.
struct ConstantError {
  ConstantErrorCode code;
  SourceSite site;
};

// Returns an error with the code, located at the expression.
std::unexpected<ConstantError> constant_error(ConstantErrorCode code, const Expression &expression);

// Evaluate a typed expression as an integer constant expression (C23 6.6p8). Return NotConstant for an operand excluded
// by 6.6p8, even one that is not evaluated. A floating operand is allowed only as the immediate operand of a cast, and
// only if it is a floating or named constant.
std::expected<IntegerValue, ConstantError> evaluate_integer_constant(const Expression &expression);

// Like evaluate_integer_constant, but accepts any operand that is not evaluated (e.g., 'x' in '1 ? 2 : x'), as C23
// 6.6p14 allows.
std::expected<IntegerValue, ConstantError> fold_integer_constant(const Expression &expression);

// Evaluate an arithmetic constant expression (C23 6.6p10), also accepting a pointer difference, as C23 6.6p14
// allows. Return NotConstant for any other operand that 6.6p10 excludes.
std::expected<ArithmeticValue, ConstantError> evaluate_arithmetic_constant(const Expression &expression,
                                                                           const DataLayout &layout);

// Returns the operand of a conditional that it evaluates, given the value of its condition (C23 6.5.15p5).
const Expression &evaluated_operand(const ConditionalExpression &conditional,
                                    const ArithmeticValue &condition) noexcept;

// Returns the initializer of a named constant or compound literal declared 'constexpr' (C23 6.6p6), or of a member
// access of one (C23 6.6p7). Looks through parentheses and the implicit conversion reading a structure or union.
// Returns NotConstant for any other expression, and for a union member that the initializer does not set (C23 6.6p16).
std::expected<const Initializer *, ConstantError> named_constant_initializer(const Expression &expression);

// Returns true if the expression is 'nullptr', an integer constant expression with the value 0, or such an expression
// cast to void * (C23 6.3.2.3p3). Parentheses around the expression are allowed.
bool is_null_pointer_constant(const Expression &expression);

} // namespace pepp::tc::c
