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
#include <variant>
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

// A real floating constant. The format of its type must be binary32 or binary64.
struct FloatingValue {
  // The value rounded to the format of the type. A binary32 value widens exactly.
  double value;
  TypeRef type;
  bool operator==(const FloatingValue &) const = default;
};

// The value of an arithmetic constant expression (C23 6.6p10).
using ArithmeticValue = std::variant<IntegerValue, FloatingValue>;

// Returns true for a value unequal to zero, including NaN but not -0.0.
bool is_nonzero(const ArithmeticValue &value) noexcept;

// Convert the value to another arithmetic type (C23 6.3.1.2 to 6.3.1.5), rounding a floating result to nearest (C23
// F.8.2p1). For an integer target other than _Bool, return Overflow if a floating value is infinite or NaN, or if its
// integral part is out of range (C23 6.3.1.4p1, F.4p1).
std::expected<ArithmeticValue, IntegerError> convert_arithmetic(ArithmeticValue value, TypeRef target) noexcept;

// Apply a unary operator to an operand already converted as `unary_operand_types` chooses (C23 6.5.3.3). Callers must
// pass '+', '-' or '!'.
ArithmeticValue apply_unary(expr::UnaryOp op, FloatingValue operand, TypeRef result) noexcept;

// Apply an arithmetic, relational or equality operator to operands already converted as `binary_operand_types` chooses
// (C23 6.5.5, 6.5.6, 6.5.8, 6.5.9). Divide as IEC 60559 does (C23 F.3p1), so division by zero gives infinity or NaN.
// Callers must evaluate '&&' and '||' by testing each operand against zero, since those operands keep their own types.
ArithmeticValue apply_binary(expr::BinaryOp op, FloatingValue lhs, FloatingValue rhs, TypeRef result) noexcept;

} // namespace pepp::tc::c