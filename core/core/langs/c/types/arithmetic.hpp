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
#include "core/langs/c/types/type_info.hpp"
#include "core/langs/expr/ir.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Return the promoted type of a non-bit-field integer operand, or an empty result for other types.
std::optional<TypeRef> integer_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Return the common type of two arithmetic operands, or an empty result for invalid operands.
std::optional<TypeRef> usual_arithmetic_type(TypeRef lhs, TypeRef rhs, const BuiltinTypes &builtins) noexcept;

// Return the result type of applying a binary operator to arithmetic operands, or an empty result if the operator
// rejects them. A comparison or logical operator yields int (C23 6.5.8p7, 6.5.9p4, 6.5.13p3, 6.5.14p3), a shift yields
// the promoted left operand (C23 6.5.7p3), and any other operator yields the usual arithmetic type. The operators
// % & ^ | << >> reject floating operands (C23 6.5.5p2, 6.5.7p2, 6.5.10p2 to 6.5.12p2).
std::optional<TypeRef> binary_result_type(expr::BinaryOp op, TypeRef lhs, TypeRef rhs,
                                          const BuiltinTypes &builtins) noexcept;

} // namespace pepp::tc::c
