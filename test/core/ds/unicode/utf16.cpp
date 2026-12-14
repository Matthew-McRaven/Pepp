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

#include <array>
#include <catch/catch.hpp>
#include <limits>
#include "core/ds/unicode/utf16.hpp"

TEST_CASE("UTF-16 encoder", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using pepp::bts::encode_utf16;
  std::array<char16_t, 2> units{};

  SECTION("encodes the first and last surrogate pairs") {
    REQUIRE(encode_utf16(0x10000, units) == 2);
    CHECK(units == std::array<char16_t, 2>{0xD800, 0xDC00});
    REQUIRE(encode_utf16(0x10FFFF, units) == 2);
    CHECK(units == std::array<char16_t, 2>{0xDBFF, 0xDFFF});
  }

  SECTION("rejects invalid scalars") {
    CHECK(encode_utf16(0xD800, units) == 0);
    CHECK(encode_utf16(0xDFFF, units) == 0);
    CHECK(encode_utf16(0x110000, units) == 0);
    CHECK(encode_utf16(std::numeric_limits<char32_t>::max(), units) == 0);
  }

  SECTION("encodes every scalar") {
    for (char32_t code_point = 0; code_point <= 0x10FFFF; ++code_point) {
      if (code_point >= 0xD800 && code_point <= 0xDFFF) continue;
      const auto size = encode_utf16(code_point, units);
      if (size == 1 && units[0] == code_point) continue;

      const auto [high, low] = units;
      if (size == 2 && high >= 0xD800 && high <= 0xDBFF && low >= 0xDC00 && low <= 0xDFFF) {
        const auto reconstructed = 0x10000 + (static_cast<char32_t>(high) - 0xD800) * 0x400 + (low - 0xDC00);
        if (reconstructed == code_point) continue;
      }

      CAPTURE(static_cast<unsigned long>(code_point), size);
      FAIL("UTF-16 units do not encode the input scalar");
    }
  }
}
