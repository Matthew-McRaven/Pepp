/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/math/bitmanip/strings.hpp"
#include <array>
#include <catch.hpp>
#include <string>
#include <string_view>

TEST_CASE("Escaped character bit ops", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  SECTION("Escape sequences") {
    CHECK(bits::escaped_to_byte(R"(\n)") == u8('\n'));
    CHECK(bits::escaped_to_byte(R"(\t)") == u8('\t'));
    CHECK(bits::escaped_to_byte(R"(\0)") == u8(0));
    CHECK(bits::escaped_to_byte(R"(\\)") == u8('\\'));
    CHECK(bits::escaped_to_byte(R"(\')") == u8('\''));
    CHECK(bits::escaped_to_byte(R"(\")") == u8('"'));
    CHECK(bits::escaped_to_byte(R"(\x41)") == u8(0x41));
    CHECK(bits::escaped_to_byte(R"(\xfF)") == u8(0xFF));
  }
  SECTION("Reject invalid escape sequences") {
    CHECK(!bits::escaped_to_byte(""));
    CHECK(!bits::escaped_to_byte("ab"));      // More than one character.
    CHECK(!bits::escaped_to_byte(R"(\q)"));   // Unknown escape.
    CHECK(!bits::escaped_to_byte(R"(\)"));    // Truncated escape.
    CHECK(!bits::escaped_to_byte(R"(\x4)"));  // Too few hex digits.
    CHECK(!bits::escaped_to_byte(R"(\x+1)")); // Not hex digits.
  }
}

TEST_CASE("GNU as escape sequences", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  struct Case {
    std::string_view text;
    std::size_t length;
    u8 value;
  };
  // Checked against GNU as 2.45.1.
  const std::array cases{Case{R"(\\1)", 2, '\\'},   Case{R"(\"1)", 2, '"'}, Case{R"(\n1)", 2, '\n'},
                         Case{R"(\v1)", 2, 0x0B},   Case{R"(\1)", 2, 1},    Case{R"(\12)", 3, 0x0A},
                         Case{R"(\1012)", 4, 'A'},  Case{R"(\0001)", 4, 0}, Case{R"(\377)", 4, 0xFF},
                         Case{R"(\0a)", 2, 0},      Case{R"(\x4)", 3, 4},   Case{R"(\x4142)", 6, 'B'},
                         Case{R"(\X1ffg)", 5, 0xFF}};
  for (const auto &[text, length, value] : cases) {
    INFO(text);
    CHECK(bits::escape_length(text, bits::NumericEscapes::Gas) == length);
    CHECK(bits::gas_escape_value(text.substr(0, length)) == value);
  }
  // GNU as silently accepts all of these, and LLVM accepts only the first three.
  for (const auto *text :
       {R"(\08)", R"(\18)", R"(\778)", R"(\8)", R"(\400)", R"(\777)", R"(\x)", R"(\xg)", R"(\a)", R"(\q)"}) {
    INFO(text);
    CHECK(bits::escape_length(text, bits::NumericEscapes::Gas) == 0);
  }
}

TEST_CASE("Bytes of hex text", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  const auto bytes = [](std::string_view text) { return bits::ascii_hex_to_byte({text.data(), text.size()}); };
  CHECK(bytes(" 0aFF\n1B ") == std::vector<u8>{0x0A, 0xFF, 0x1B});
  // Reject an odd digit, and any other character as the first or second digit of a pair.
  for (const auto *text : {"0AF", "0A zz", "0A 0z", "0A z0"}) {
    INFO(text);
    CHECK(!bytes(text));
  }
}

TEST_CASE("Extract C strings from span", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  using namespace std::string_view_literals;
  const auto view = [](std::string_view sv) { return bits::until_nul(bits::span<const char>(sv.data(), sv.size())); };
  CHECK(view("abc\0def"sv) == "abc");
  CHECK(view("abc"sv) == "abc");
  CHECK(view("\0abc"sv).empty());
  CHECK(view(""sv).empty());
}

TEST_CASE("Saturating integer parse", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  constexpr u64 max = std::numeric_limits<u64>::max();
  CHECK(bits::saturating_u64("42", 10) == 42);
  CHECK(bits::saturating_u64("FFFFFFFFFFFFFFFF", 16) == max);
  CHECK(bits::saturating_u64("18446744073709551616", 10) == max);
  CHECK(bits::saturating_u64("10000000000000000", 16) == max);
}

TEST_CASE("Floating-point parse", "[scope:core][scope:core.math][kind:unit][arch:*]") {
  CHECK(bits::from_chars_exact<double>("1.5e2") == 150.0);
  CHECK(bits::from_chars_exact<double>("1e-400") == 0.0);
  CHECK(bits::from_chars_exact<float>("1e999").error() == std::errc::result_out_of_range);
  CHECK(bits::from_chars_exact<double>("1.5z").error() == std::errc::invalid_argument);
}

TEST_CASE("Integer literals", "[scope:core][scope:core.math][kind:unit][arch:*]") {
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
