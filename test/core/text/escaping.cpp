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
#include "core/text/escaping.hpp"
#include <array>
#include <catch.hpp>
#include <string_view>

TEST_CASE("Escaped character bit ops", "[scope:core][scope:core.text][kind:unit][arch:*]") {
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

TEST_CASE("GNU as escape sequences", "[scope:core][scope:core.text][kind:unit][arch:*]") {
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
    CHECK(bits::escaped_to_byte(text.substr(0, length), bits::NumericEscapes::Gas) == value);
  }
  // GNU as silently accepts all of these, and LLVM accepts only the first three.
  for (const auto *text :
       {R"(\08)", R"(\18)", R"(\778)", R"(\8)", R"(\400)", R"(\777)", R"(\x)", R"(\xg)", R"(\a)", R"(\q)"}) {
    INFO(text);
    CHECK(bits::escape_length(text, bits::NumericEscapes::Gas) == 0);
  }
}
