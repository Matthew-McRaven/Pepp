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
#include "core/integers.h"
#include "core/math/bitmanip/mask.hpp"

// Callers must pass a width of 1 to 64 bits. Functions truncate operands and results to it, except shift counts.
// A checked_ function returns Overflow for a signed result outside the width, and the others wrap.
namespace bits {

// Why an integer operation has no value.
enum class IntegerError : u8 { DivisionByZero, Overflow, ShiftOutOfRange };

namespace detail {
constexpr i64 get_sext_value(u64 value, u8 width) { return static_cast<i64>(sign_extend_bits(value, width)); }
constexpr bool is_zero(u64 value, u8 width) { return (value & mask_bits(width)) == 0; }
constexpr bool is_negative(u64 value, u8 width) { return get_sext_value(value, width) < 0; }
constexpr bool is_min_signed_value(u64 value, u8 width) { return (value & mask_bits(width)) == u64{1} << (width - 1); }
// C++ leaves INT64_MIN / -1 and INT64_MIN % -1 undefined, so test for this pair before dividing.
constexpr bool is_sdiv_overflow(u64 lhs, u64 rhs, u8 width) {
  return is_min_signed_value(lhs, width) && get_sext_value(rhs, width) == -1;
}
} // namespace detail

constexpr std::expected<u64, IntegerError> udiv(u64 lhs, u64 rhs, u8 width) {
  if (detail::is_zero(rhs, width)) return std::unexpected(IntegerError::DivisionByZero);
  else return (lhs & mask_bits(width)) / (rhs & mask_bits(width));
}

constexpr std::expected<u64, IntegerError> urem(u64 lhs, u64 rhs, u8 width) {
  if (detail::is_zero(rhs, width)) return std::unexpected(IntegerError::DivisionByZero);
  else return (lhs & mask_bits(width)) % (rhs & mask_bits(width));
}

constexpr std::expected<u64, IntegerError> sdiv(u64 lhs, u64 rhs, u8 width) {
  if (detail::is_zero(rhs, width)) return std::unexpected(IntegerError::DivisionByZero);
  else if (detail::is_sdiv_overflow(lhs, rhs, width)) return lhs & mask_bits(width);
  const i64 quotient = detail::get_sext_value(lhs, width) / detail::get_sext_value(rhs, width);
  return static_cast<u64>(quotient) & mask_bits(width);
}

constexpr std::expected<u64, IntegerError> srem(u64 lhs, u64 rhs, u8 width) {
  if (detail::is_zero(rhs, width)) return std::unexpected(IntegerError::DivisionByZero);
  else if (detail::is_sdiv_overflow(lhs, rhs, width)) return u64{0};
  const i64 remainder = detail::get_sext_value(lhs, width) % detail::get_sext_value(rhs, width);
  return static_cast<u64>(remainder) & mask_bits(width);
}

constexpr std::expected<u64, IntegerError> shl(u64 lhs, u64 rhs, u8 width) {
  if (rhs >= width) return std::unexpected(IntegerError::ShiftOutOfRange);
  else return (lhs << rhs) & mask_bits(width);
}

constexpr std::expected<u64, IntegerError> lshr(u64 lhs, u64 rhs, u8 width) {
  if (rhs >= width) return std::unexpected(IntegerError::ShiftOutOfRange);
  else return (lhs & mask_bits(width)) >> rhs;
}

constexpr std::expected<u64, IntegerError> ashr(u64 lhs, u64 rhs, u8 width) {
  if (rhs >= width) return std::unexpected(IntegerError::ShiftOutOfRange);
  else return static_cast<u64>(detail::get_sext_value(lhs, width) >> rhs) & mask_bits(width);
}

constexpr std::expected<u64, IntegerError> checked_sadd(u64 lhs, u64 rhs, u8 width) {
  const u64 sum = (lhs + rhs) & mask_bits(width);
  const bool lhs_negative = detail::is_negative(lhs, width);
  if (lhs_negative == detail::is_negative(rhs, width) && lhs_negative != detail::is_negative(sum, width))
    return std::unexpected(IntegerError::Overflow);
  else return sum;
}

constexpr std::expected<u64, IntegerError> checked_ssub(u64 lhs, u64 rhs, u8 width) {
  const u64 difference = (lhs - rhs) & mask_bits(width);
  const bool lhs_negative = detail::is_negative(lhs, width);
  if (lhs_negative != detail::is_negative(rhs, width) && lhs_negative != detail::is_negative(difference, width))
    return std::unexpected(IntegerError::Overflow);
  else return difference;
}

constexpr std::expected<u64, IntegerError> checked_smul(u64 lhs, u64 rhs, u8 width) {
  const u64 product = (lhs * rhs) & mask_bits(width);
  // The quotient test misses the most negative value times -1, so test for that pair too.
  const auto quotient = sdiv(product, rhs, width);
  if (quotient && (*quotient != (lhs & mask_bits(width)) || detail::is_sdiv_overflow(lhs, rhs, width)))
    return std::unexpected(IntegerError::Overflow);
  else return product;
}

constexpr std::expected<u64, IntegerError> checked_sdiv(u64 lhs, u64 rhs, u8 width) {
  if (detail::is_sdiv_overflow(lhs, rhs, width)) return std::unexpected(IntegerError::Overflow);
  else return sdiv(lhs, rhs, width);
}

constexpr std::expected<u64, IntegerError> checked_sshl(u64 lhs, u64 rhs, u8 width) {
  const auto shifted = shl(lhs, rhs, width);
  if (!shifted) return shifted;
  else if (*ashr(*shifted, rhs, width) != (lhs & mask_bits(width))) return std::unexpected(IntegerError::Overflow);
  else return shifted;
}

} // namespace bits
