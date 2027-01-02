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
#include <limits>
#include "core/integers.h"
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/type_table.hpp"
#include "core/langs/expr/operators.hpp"
#include "core/math/bitmanip/arithmetic.hpp"

namespace pepp::tc::c {

// An integer constant and its type. The type must be at most 64 bits wide.
struct IntegerValue {
  // The two's complement pattern, zero above the width of the type.
  u64 bits;
  TypeRef type;
  bool operator==(const IntegerValue &) const = default;
};
static_assert(max_bit_int_width <= std::numeric_limits<u64>::digits);

// Why an operation has no value. Each error is undefined behavior (C23 6.5p5, 6.5.5p6 to p7, 6.5.7p3 to p4), and a
// constant expression must evaluate to a value in range (C23 6.6p4).
using bits::IntegerError;

// Returns the value extended to 64 bits, by sign for a signed type. An unsigned value above INT64_MAX gives a negative
// number.
i64 as_signed(IntegerValue value) noexcept;

// Returns false for an unsigned value, otherwise true if the value is below zero.
bool is_negative(IntegerValue value) noexcept;

// Returns true if the value is in the range of the integer type.
bool fits(IntegerValue value, TypeRef type) noexcept;

// Convert the value to another integer type (C23 6.3.1.2p1, 6.3.1.3). A value outside a signed target wraps, as C23
// 6.3.1.3p3 lets an implementation define.
IntegerValue convert_integer(IntegerValue value, TypeRef target) noexcept;

// Convert a floating value to an integer type, discarding the fraction (C23 6.3.1.4p1). Return Overflow if the
// target cannot hold the integral part or the value is infinite or NaN. Convert any nonzero value to 1 in _Bool (C23
// 6.3.1.2p1).
std::expected<IntegerValue, IntegerError> convert_floating(double value, TypeRef target) noexcept;

// Apply a unary operator to an operand already converted as `unary_operand_types` chooses. Negating the most negative
// signed number returns Overflow.
std::expected<IntegerValue, IntegerError> apply_unary(expr::UnaryOp op, IntegerValue operand, TypeRef result) noexcept;

// Apply a binary operator to operands already converted as `binary_operand_types` chooses. A shift keeps the type of
// each operand, and '&&' and '||' use both operands, so the caller short-circuits first.
std::expected<IntegerValue, IntegerError> apply_binary(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs,
                                                       TypeRef result) noexcept;

} // namespace pepp::tc::c
