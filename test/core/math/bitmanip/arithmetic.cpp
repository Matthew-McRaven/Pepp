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

#include "core/math/bitmanip/arithmetic.hpp"
#include <catch/catch.hpp>

TEST_CASE("Integer arithmetic at a width", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  using bits::IntegerError;
  STATIC_REQUIRE(bits::sdiv(u64{1} << 63, ~u64{0}, 64) == u64{1} << 63);
  STATIC_REQUIRE(bits::srem(u64{1} << 63, ~u64{0}, 64) == u64{0});

  for (const u8 width : {8, 13, 16, 32, 64}) {
    CAPTURE(+width);
    const u64 minus_one = bits::mask_bits(width);
    const u64 max = minus_one >> 1, min = max + 1, half = min >> 1;
    // Every function must ignore these bits above the width.
    const u64 high = ~minus_one;

    for (const auto divide : {bits::udiv, bits::urem, bits::sdiv, bits::srem, bits::checked_sdiv})
      CHECK(divide(max, high, width) == std::unexpected(IntegerError::DivisionByZero));
    for (const auto shift : {bits::shl, bits::lshr, bits::ashr, bits::checked_sshl}) {
      CHECK(shift(1, width, width) == std::unexpected(IntegerError::ShiftOutOfRange));
      CHECK(shift(1, u64{1} << 32, width) == std::unexpected(IntegerError::ShiftOutOfRange));
    }

    CHECK(bits::udiv(high | minus_one, high | 2, width) == max);
    CHECK(bits::urem(high | minus_one, high | 2, width) == u64{1});
    CHECK(bits::sdiv(high | min, high | 2, width) == (min | half));
    CHECK(bits::srem(high | (minus_one - 6), high | 2, width) == minus_one);
    CHECK(bits::sdiv(min, minus_one, width) == min);
    CHECK(bits::srem(min, minus_one, width) == u64{0});
    CHECK(bits::shl(high | minus_one, width - 1, width) == min);
    CHECK(bits::lshr(high | min, width - 1, width) == u64{1});
    CHECK(bits::ashr(high | min, width - 1, width) == minus_one);

    CHECK(bits::checked_sadd(high | (max - 1), high | 1, width) == max);
    CHECK(bits::checked_sadd(min + 1, minus_one, width) == min);
    CHECK(bits::checked_sadd(max, 1, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_sadd(min, minus_one, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_ssub(max - 1, minus_one, width) == max);
    CHECK(bits::checked_ssub(high | (min + 1), high | 1, width) == min);
    CHECK(bits::checked_ssub(max, minus_one, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_ssub(min, 1, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_smul(max, 1, width) == max);
    CHECK(bits::checked_smul(0 - half, high | 2, width) == min);
    CHECK(bits::checked_smul(min, 0, width) == u64{0});
    CHECK(bits::checked_smul(half, 2, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_smul(~half, 2, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_smul(min, minus_one, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_smul(minus_one, min, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_sdiv(min, 1, width) == min);
    CHECK(bits::checked_sdiv(max, minus_one, width) == min + 1);
    CHECK(bits::checked_sdiv(min, minus_one, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_sshl(max, 0, width) == max);
    CHECK(bits::checked_sshl(high | minus_one, width - 1, width) == min);
    CHECK(bits::checked_sshl(1, width - 1, width) == std::unexpected(IntegerError::Overflow));
    CHECK(bits::checked_sshl(~half, 1, width) == std::unexpected(IntegerError::Overflow));
  }
}
