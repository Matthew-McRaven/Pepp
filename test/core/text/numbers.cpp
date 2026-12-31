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
#include "core/text/numbers.hpp"
#include <catch.hpp>
#include <limits>

TEST_CASE("Saturating integer parse", "[scope:core][scope:core.text][kind:unit][arch:*]") {
  constexpr u64 max = std::numeric_limits<u64>::max();
  CHECK(bits::saturating_u64("42", 10) == 42);
  CHECK(bits::saturating_u64("FFFFFFFFFFFFFFFF", 16) == max);
  CHECK(bits::saturating_u64("18446744073709551616", 10) == max);
  CHECK(bits::saturating_u64("10000000000000000", 16) == max);
}

TEST_CASE("Floating-point parse", "[scope:core][scope:core.text][kind:unit][arch:*]") {
  CHECK(bits::from_chars_exact<double>("1.5e2") == 150.0);
  CHECK(bits::from_chars_exact<double>("1e-400") == 0.0);
  CHECK(bits::from_chars_exact<float>("1e999").error() == std::errc::result_out_of_range);
  CHECK(bits::from_chars_exact<double>("1.5z").error() == std::errc::invalid_argument);
}

TEST_CASE("Integer literals", "[scope:core][scope:core.text][kind:unit][arch:*]") {
  SECTION("C") {
    CHECK(bits::c_integer("42") == bits::ParsedInteger{42, bits::Radix::Decimal});
    CHECK(bits::c_integer("0XfF") == bits::ParsedInteger{0xFF, bits::Radix::Hexadecimal});
    CHECK(bits::c_integer("0xFFFFFFFFFFFFFFFF") == bits::ParsedInteger{~u64{0}, bits::Radix::Hexadecimal});
    CHECK(bits::c_integer("010") == bits::ParsedInteger{10, bits::Radix::Decimal});
    for (const auto *word : {"", "0x", "12ab", "-5", "18446744073709551616"}) {
      INFO(word);
      CHECK(!bits::c_integer(word));
    }
  }
  SECTION("ld") {
    CHECK(bits::ld_integer("$10K") == bits::ParsedInteger{0x4000, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("0x10M") == bits::ParsedInteger{0x1000000, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("4k") == bits::ParsedInteger{4096, bits::Radix::Decimal});
    CHECK(bits::ld_integer("010") == bits::ParsedInteger{8, bits::Radix::Octal});
    CHECK(bits::ld_integer("10h") == bits::ParsedInteger{0x10, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("ax") == bits::ParsedInteger{0xA, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("deadh") == bits::ParsedInteger{0xDEAD, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("101b") == bits::ParsedInteger{5, bits::Radix::Binary});
    CHECK(bits::ld_integer("17o") == bits::ParsedInteger{15, bits::Radix::Octal});
    CHECK(bits::ld_integer("25d") == bits::ParsedInteger{25, bits::Radix::Decimal});
    CHECK(bits::ld_integer("1bh") == bits::ParsedInteger{0x1B, bits::Radix::Hexadecimal});
    CHECK(bits::ld_integer("0x") == bits::ParsedInteger{0, bits::Radix::Hexadecimal}); // 0 with an x suffix.
    // Names, invalid digits for the base, and values past 64 bits.
    for (const auto *word : {"bad", "fade", "08", "0b11", "12b", "1fd", "19o", "$", "17592186044416M"}) {
      INFO(word);
      CHECK(!bits::ld_integer(word));
    }
  }
}
