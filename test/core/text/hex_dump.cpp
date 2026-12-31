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
#include "core/text/hex_dump.hpp"
#include <array>
#include <catch.hpp>
#include <string>
#include <string_view>
#include <vector>

TEST_CASE("Bytes of hex text", "[scope:core][scope:core.text][kind:unit][arch:*]") {
  const auto bytes = [](std::string_view text) { return bits::ascii_hex_to_byte({text.data(), text.size()}); };
  CHECK(bytes(" 0aFF\n1B ") == std::vector<u8>{0x0A, 0xFF, 0x1B});
  // Reject an odd digit, and any other character as the first or second digit of a pair.
  for (const auto *text : {"0AF", "0A zz", "0A 0z", "0A z0"}) {
    INFO(text);
    CHECK(!bytes(text));
  }
}

TEST_CASE("Text of bytes", "[scope:core][scope:core.text][kind:unit][arch:*]") {
  const std::array<u8, 5> bytes{0x00, 0xFE, 'A', '~', 0x7F};
  const std::array<bits::SeparatorRule, 1> rules{{{.separator = ' ', .modulus = 1}}};
  std::string hex(15, '\0'), printable(5, '\0');
  CHECK(bits::bytes_to_ascii_hex(hex, bytes, rules) == hex.size());
  CHECK(hex == "00 FE 41 7E 7F ");
  CHECK(bits::bytes_to_printable_ascii(printable, bytes, {}) == printable.size());
  CHECK(printable == "..A~.");
}
