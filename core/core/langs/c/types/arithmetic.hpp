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

namespace pepp::tc::c {

class BuiltinTypes;

// Return the promoted type of a non-bit-field integer operand, or an empty result for other types.
std::optional<TypeRef> integer_promotion(TypeRef type, const BuiltinTypes &builtins) noexcept;

// Return the common type of two arithmetic operands, or an empty result for invalid operands.
std::optional<TypeRef> usual_arithmetic_type(TypeRef lhs, TypeRef rhs, const BuiltinTypes &builtins) noexcept;

} // namespace pepp::tc::c
