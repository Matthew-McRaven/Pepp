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

namespace pepp::tc::c {

struct BitIntType {
  // For signed types, the width includes the sign bit.
  u16 width;
  bool is_unsigned;
  bool operator==(const BitIntType &) const = default;
};

enum class BitIntError : u8 { TooNarrow, TooWide };

// Our value of BITINT_MAXWIDTH, the minimum allowed by C23 5.2.4.2.1p1. We have no multi-word lowering for a wider
// _BitInt.
inline constexpr u16 max_bit_int_width = 64;

// Returns the bit-precise integer type of the width, or TooNarrow if an unsigned width is below 1 or a signed width
// below 2, or TooWide above max_bit_int_width (C23 6.7.2p4).
inline std::expected<BitIntType, BitIntError> make_bit_int(u64 width, bool is_unsigned) noexcept {
  if (width < (is_unsigned ? 1 : 2)) return std::unexpected(BitIntError::TooNarrow);
  else if (width > max_bit_int_width) return std::unexpected(BitIntError::TooWide);
  else return BitIntType{static_cast<u16>(width), is_unsigned};
}

} // namespace pepp::tc::c
