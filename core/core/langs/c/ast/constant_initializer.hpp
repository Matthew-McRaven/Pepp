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
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/expression.hpp"

namespace pepp::tc::c {

// Returns a constant expression of the type for an arithmetic 'constexpr' object, or the checked initializer for a
// pointer, nullptr_t, structure or union (C23 6.6p7). Returns an error for an initializer rejected by C23 6.7.1p5
// (e.g., a value not exactly representable in the type). Callers must pass the unconverted initializer.
std::expected<Initializer, ConstantError> evaluate_named_constant(const Expression &initializer, TypeRef type);

// Returns the result of evaluate_named_constant for the initializer of a 'constexpr' scalar or of a subobject of one,
// after looking through an implicit conversion at the top. Callers must pass the initializer converted to the type.
std::expected<Initializer, ConstantError> evaluate_named_constant_initializer(const Expression &converted,
                                                                              TypeRef type);

// Check that the initializer of a static or 'constexpr' object is a constant expression (C23 6.7.10p5).
std::expected<void, ConstantError> check_constant_initializer(const Expression &initializer);

} // namespace pepp::tc::c
