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

namespace pepp::tc::c {

// Require the initializer of a static object to be a constant expression (C23 6.7.10p5). An integer initializer must be
// an integer constant expression, except a conversion of a floating operand, which needs only constant operands like a
// floating initializer (C23 6.6p10). A pointer or nullptr_t initializer must be an address constant, optionally plus or
// minus an integer constant expression (C23 6.6p9, p11, p12), or a conditional with an integer constant condition and
// an address constant in the evaluated operand. A pointer or nullptr_t converted implicitly to _Bool must be an address
// constant (C23 6.6p9), because initialization converts like simple assignment (C23 6.7.10p12). Return
// NotConstantInitializer for the first operand that is not constant, or the evaluator's code for an integer operation
// with no value (e.g., ConstantDivisionByZero).
std::expected<void, ParseError> check_constant_initializer(const Expression &initializer);

} // namespace pepp::tc::c
