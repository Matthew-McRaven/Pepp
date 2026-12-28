/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include <concepts>
#include <optional>
#include "../../integers.h"

namespace bits {
/*
 * 01 => 0
 * 02 => 1
 * 04 => 2
 * 08 => 3
 * 16 => 4
 * 32 => 5
 * etc
 *
 *Will throw if value == 0.
 */
u8 ceil_log2(u64 value);
/*
 * 01 => 0
 * 02 => 1
 * 03 => 2
 * 04 => 2
 * 08 => 3
 * 16 => 4
 * 31 => 5
 * 32 => 5
 * etc
 */
u64 nearest_power_of_two(u64 value);

static constexpr u64 ceil_div(u64 a, size_t b) noexcept { return (a + b - 1) / b; }
// Both assume power-of-two aligns.
template <std::unsigned_integral T> constexpr T align_down(T x, std::size_t a) noexcept { return x & ~(T(a) - 1); }
template <std::unsigned_integral T> constexpr T align_up(T x, std::size_t a) noexcept {
  if (a <= 1) return x;
  else return (x + (a - 1)) & ~(T(a) - 1);
}
// Returns nullopt if the result exceeds the limit. Unlike align_up, throws std::logic_error for an alignment of 0.
std::optional<u64> checked_align_up(u64 x, u64 a, u64 limit);
// Round x up to a multiple of a, which need not be a power of two. Returns x if a is 0.
constexpr u64 round_up(u64 x, u64 a) noexcept {
  if (a == 0) return x;
  const u64 remainder = x % a;
  return remainder == 0 ? x : x + (a - remainder);
}
static constexpr bool is_aligned(u64 x, std::size_t a) { return a <= 1 || (x & (u64(a) - 1)) == 0; }

constexpr u64 unsigned_bitcount(u64 value) noexcept { return std::bit_width(value); }
constexpr u64 unsigned_bytecount(u64 value) noexcept { return (unsigned_bitcount(value) + 7) / 8; }
constexpr u64 signed_bitcount(i64 value) noexcept {
  // If negative, computes ~value, otherwise returns value unchanged. Find the leading 1 in the result, which is
  // bit_width. Lastly, add 1 to account for sign bit.
  return std::bit_width(static_cast<u64>(value ^ (value >> 63))) + 1;
};
constexpr u64 signed_bytecount(i64 value) noexcept { return (signed_bitcount(value) + 7) / 8; }

constexpr u64 min_bitcount(i64 value) noexcept {
  if (value < 0) return signed_bitcount(value);
  else return unsigned_bitcount(static_cast<u64>(value));
}

constexpr bool int_fits(u64 value, u8 bytecount) noexcept { return min_bitcount(value) <= bytecount * 8; }
} // namespace bits
