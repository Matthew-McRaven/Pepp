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
#include "core/langs/c/types/integer_value.hpp"
#include <cmath>
#include <variant>
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// Returns the width of an integer type of at most 64 bits.
u8 width_of(TypeRef type) noexcept { return static_cast<u8>(integer_traits(type)->width); }

// Returns the value sign-extended to 64 bits if its type is signed, otherwise zero-extended.
u64 extended(IntegerValue value) noexcept {
  return integer_traits(value.type)->is_signed ? bits::sign_extend_bits(value.bits, width_of(value.type)) : value.bits;
}

// Returns the pattern truncated to the width of the type, or 1 if the pattern is nonzero and the type is _Bool.
IntegerValue make(u64 pattern, TypeRef type) noexcept {
  if (is_bool(type)) return {pattern != 0, type};
  else return {pattern & bits::mask_bits(width_of(type)), type};
}

// Returns the pattern as a value of the type, or the error.
std::expected<IntegerValue, IntegerError> with_type(std::expected<u64, IntegerError> pattern, TypeRef type) noexcept {
  return pattern.transform([&](u64 value) { return IntegerValue{value, type}; });
}

// Returns the sum, difference or product of two operands of the result type. A signed result out of range is
// Overflow, and an unsigned result wraps.
std::expected<IntegerValue, IntegerError> additive_or_multiply(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs,
                                                               TypeRef result) noexcept {
  using enum expr::BinaryOp;
  const bool is_signed = integer_traits(result)->is_signed;
  const u8 width = width_of(result);
  if (op == Add)
    return is_signed ? with_type(bits::checked_sadd(lhs.bits, rhs.bits, width), result)
                     : make(lhs.bits + rhs.bits, result);
  else if (op == Subtract)
    return is_signed ? with_type(bits::checked_ssub(lhs.bits, rhs.bits, width), result)
                     : make(lhs.bits - rhs.bits, result);
  else
    return is_signed ? with_type(bits::checked_smul(lhs.bits, rhs.bits, width), result)
                     : make(lhs.bits * rhs.bits, result);
}

// Returns the quotient or remainder, or DivisionByZero or Overflow (C23 6.5.5p6, p7).
std::expected<IntegerValue, IntegerError> divide(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs,
                                                 TypeRef result) noexcept {
  const bool is_quotient = op == expr::BinaryOp::Divide;
  const u8 width = width_of(result);
  if (!integer_traits(result)->is_signed)
    return with_type(is_quotient ? bits::udiv(lhs.bits, rhs.bits, width) : bits::urem(lhs.bits, rhs.bits, width),
                     result);
  // An unrepresentable quotient makes the remainder undefined too (C23 6.5.5p7).
  const auto quotient = bits::checked_sdiv(lhs.bits, rhs.bits, width);
  return with_type(is_quotient || !quotient ? quotient : bits::srem(lhs.bits, rhs.bits, width), result);
}

// Returns the left operand shifted by the right operand (C23 6.5.7p3 to p5). The result has the type of the left
// operand.
std::expected<IntegerValue, IntegerError> shift(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs,
                                                TypeRef result) noexcept {
  const bool is_signed = integer_traits(result)->is_signed;
  const u8 width = width_of(result);
  // Sign extension makes a negative count exceed every width.
  const u64 count = extended(rhs);
  // Like lowered code, >> keeps the sign of a negative operand (C23 6.5.7p5).
  if (op == expr::BinaryOp::ShiftRight)
    return with_type(is_signed ? bits::ashr(lhs.bits, count, width) : bits::lshr(lhs.bits, count, width), result);
  else if (!is_signed) return with_type(bits::shl(lhs.bits, count, width), result);
  // A signed left shift is defined only for a nonnegative operand and a representable result (C23 6.5.7p4).
  else if (is_negative(lhs) && count < width) return std::unexpected(IntegerError::Overflow);
  else return with_type(bits::checked_sshl(lhs.bits, count, width), result);
}

// Returns true if the operator's relation holds between two operands of the same type.
bool compare(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs) noexcept {
  using enum expr::BinaryOp;
  const bool is_signed = integer_traits(lhs.type)->is_signed;
  switch (op) {
  case Less: return is_signed ? as_signed(lhs) < as_signed(rhs) : lhs.bits < rhs.bits;
  case LessEqual: return is_signed ? as_signed(lhs) <= as_signed(rhs) : lhs.bits <= rhs.bits;
  case Greater: return is_signed ? as_signed(lhs) > as_signed(rhs) : lhs.bits > rhs.bits;
  case GreaterEqual: return is_signed ? as_signed(lhs) >= as_signed(rhs) : lhs.bits >= rhs.bits;
  case Equal: return lhs.bits == rhs.bits;
  default: return lhs.bits != rhs.bits;
  }
}

} // namespace

i64 as_signed(IntegerValue value) noexcept { return static_cast<i64>(extended(value)); }

bool is_negative(IntegerValue value) noexcept { return integer_traits(value.type)->is_signed && as_signed(value) < 0; }

bool fits(IntegerValue value, TypeRef type) noexcept {
  const auto traits = *integer_traits(type);
  const u64 number = extended(value);
  if (is_negative(value)) return traits.is_signed && number == bits::sign_extend_bits(number, width_of(type));
  // Test the bits below the sign bit, since sign-extending an unsigned value above INT64_MAX makes it negative.
  else return (number & ~bits::mask_bits(width_of(type) - traits.is_signed)) == 0;
}

IntegerValue convert_integer(IntegerValue value, TypeRef target) noexcept { return make(extended(value), target); }

std::expected<IntegerValue, IntegerError> convert_floating(double value, TypeRef target) noexcept {
  if (is_bool(target)) return IntegerValue{value != 0, target};
  const auto traits = *integer_traits(target);
  const double whole = std::trunc(value);
  const double upper_bound = std::ldexp(1.0, traits.is_signed ? traits.width - 1 : traits.width);
  const double lowest = traits.is_signed ? -upper_bound : 0.0;
  // Negate the range test, since a NaN fails every comparison and must overflow.
  if (!(whole >= lowest && whole < upper_bound)) return std::unexpected(IntegerError::Overflow);
  else return make(whole < 0 ? static_cast<u64>(static_cast<i64>(whole)) : static_cast<u64>(whole), target);
}

std::expected<IntegerValue, IntegerError> apply_unary(expr::UnaryOp op, IntegerValue operand, TypeRef result) noexcept {
  using enum expr::UnaryOp;
  switch (op) {
  case Plus: return make(operand.bits, result);
  case Minus:
    if (!integer_traits(result)->is_signed) return make(0 - operand.bits, result);
    else return with_type(bits::checked_ssub(0, operand.bits, width_of(result)), result);
  case BitNot: return make(~operand.bits, result);
  case LogicalNot: return make(operand.bits == 0, result);
  }
  PEPP_UNREACHABLE();
}

std::expected<IntegerValue, IntegerError> apply_binary(expr::BinaryOp op, IntegerValue lhs, IntegerValue rhs,
                                                       TypeRef result) noexcept {
  using enum expr::BinaryOp;
  switch (op) {
  case Add: [[fallthrough]];
  case Subtract: [[fallthrough]];
  case Multiply: return additive_or_multiply(op, lhs, rhs, result);
  case Divide: [[fallthrough]];
  case Modulo: return divide(op, lhs, rhs, result);
  case ShiftLeft: [[fallthrough]];
  case ShiftRight: return shift(op, lhs, rhs, result);
  case Less: [[fallthrough]];
  case LessEqual: [[fallthrough]];
  case Greater: [[fallthrough]];
  case GreaterEqual: [[fallthrough]];
  case Equal: [[fallthrough]];
  case NotEqual: return make(compare(op, lhs, rhs), result);
  case BitAnd: return make(lhs.bits & rhs.bits, result);
  case BitXor: return make(lhs.bits ^ rhs.bits, result);
  case BitOr: return make(lhs.bits | rhs.bits, result);
  case LogicalAnd: return make(lhs.bits != 0 && rhs.bits != 0, result);
  case LogicalOr: return make(lhs.bits != 0 || rhs.bits != 0, result);
  }
  PEPP_UNREACHABLE();
}

} // namespace pepp::tc::c
