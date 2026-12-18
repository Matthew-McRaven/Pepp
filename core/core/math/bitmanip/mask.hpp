/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/integers.h"

namespace bits {
// Convert a bit count to a mask.
// e.g., 3=>0x7
constexpr uint64_t mask_bits(uint8_t bitCount) { return bitCount >= 64 ? ~0ull : (1ull << bitCount) - 1; }
// Sign-extend the low bits of a value to 64 bits. A width of zero or at least 64 returns the value unchanged.
constexpr uint64_t sign_extend_bits(uint64_t value, uint8_t bitCount) {
  if (bitCount == 0 || bitCount >= 64) return value;
  const uint64_t sign = 1ull << (bitCount - 1);
  return ((value & mask_bits(bitCount)) ^ sign) - sign;
}
// Convert a byte count to a mask.
// e.g., 1=>0xFF
// 2=> 0xFFFF
constexpr uint64_t mask(uint8_t byteCount) { return mask_bits(byteCount >= 8 ? 64 : byteCount * 8); }
// Maximum signed two's-complement value for byteCount bytes (e.g., 2 => 0x7FFF).
constexpr uint64_t max_signed(uint8_t byteCount) { return mask(byteCount) >> 1; }
// Sign-extend the low byteCount bytes of value to 64 bits.
constexpr uint64_t sign_extend(uint64_t value, uint8_t byteCount) {
  return sign_extend_bits(value, byteCount >= 8 ? 64 : byteCount * 8);
}
// Returns true if the two's complement pattern is in the signed or unsigned range of the width, for a pattern that
// stores a negative number if negative is true. Callers must pass a width from 1 to 64 bits.
constexpr bool fits_signed_or_unsigned(uint64_t pattern, bool negative, uint8_t bitCount) {
  const uint64_t max = mask_bits(bitCount);
  // Negate the pattern to get the magnitude.
  return negative ? 0 - pattern <= max / 2 + 1 : pattern <= max;
}
struct MaskedBits {
  u8 byteCount = 0;
  u64 bitPattern = 0, mask = 0;
  u64 operator()();
  bool operator==(const MaskedBits &other) const;
};
} // namespace bits
