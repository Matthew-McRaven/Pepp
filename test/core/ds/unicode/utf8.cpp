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
#include <random>
#include <utility>
#include "core/ds/unicode/scalar.hpp"
#include "core/ds/unicode/utf8.hpp"

TEST_CASE("UTF-8 codec", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;

  SECTION("checks scalar boundaries") {
    CHECK(is_valid_scalar(0));
    CHECK(is_valid_scalar(0xD7FF));
    CHECK(!is_valid_scalar(0xD800));
    CHECK(!is_valid_scalar(0xDFFF));
    CHECK(is_valid_scalar(0xE000));
    CHECK(is_valid_scalar(0x10FFFF));
    CHECK(!is_valid_scalar(0x110000));
    CHECK(!is_valid_scalar(std::numeric_limits<char32_t>::max()));
  }

  SECTION("round-trips 1-, 2-, 3-, and 4-byte code points") {
    constexpr std::array<std::pair<char32_t, std::size_t>, 6> cases = {{
        {U'A', 1},
        {U'\0', 1},
        {U'\u00E9', 2},
        {U'\u03B1', 2},
        {U'\u221E', 3},
        {U'\U0001D6C1', 4},
    }};
    for (const auto &[cp, expected_len] : cases) {
      std::array<char, 4> buf{};
      const auto len = encode_utf8(cp, buf);
      REQUIRE(len == expected_len);
      const auto decoded = decode_utf8(std::string_view(buf.data(), len));
      REQUIRE(decoded.has_value());
      CHECK(decoded->code_point == cp);
      CHECK(decoded->length == expected_len);
    }
  }

  SECTION("rejects invalid, truncated, overlong, and surrogate sequences") {
    CHECK(!decode_utf8(""));
    CHECK(!decode_utf8("\x80"));
    CHECK(!decode_utf8("\xC2"));
    CHECK(!decode_utf8("\xC0\xAF"));
    CHECK(!decode_utf8("\xE0\x80\xAF"));
    CHECK(!decode_utf8("\xED\xA0\x80"));
    CHECK(!decode_utf8("\xF4\x90\x80\x80"));

    std::array<char, 4> buf{};
    CHECK(encode_utf8(0xD800, buf) == 0);
    CHECK(encode_utf8(0x110000, buf) == 0);

    std::string out = "ok";
    CHECK(!append_utf8(out, 0xDFFF));
    CHECK(out == "ok");
    CHECK(append_utf8(out, U'\u03C0'));
    CHECK(out == "ok\xCF\x80");
  }

  SECTION("round-trips every scalar value") {
    for (char32_t code_point = 0; code_point <= 0x10FFFF; ++code_point) {
      if (code_point >= 0xD800 && code_point <= 0xDFFF) continue;
      std::array<char, 4> bytes{};
      const auto size = encode_utf8(code_point, bytes);
      const auto decoded = size <= bytes.size() ? decode_utf8({bytes.data(), size}) : std::nullopt;
      if (!decoded || decoded->code_point != code_point || decoded->length != size) {
        CAPTURE(static_cast<unsigned long>(code_point), size);
        FAIL("UTF-8 round trip changed the code point or length");
      }
    }
  }

  SECTION("successful decodes re-encode to the consumed prefix") {
    std::mt19937 random(0);
    std::array<char, 8> bytes{};

    for (std::size_t sample = 0; sample < 4096; ++sample) {
      for (auto &byte : bytes) byte = static_cast<char>(random());
      const std::string_view input(bytes.data(), sample % (bytes.size() + 1));
      const auto decoded = decode_utf8(input);
      if (!decoded) continue;

      CAPTURE(input);
      std::array<char, 4> encoded{};
      const auto size = encode_utf8(decoded->code_point, encoded);
      REQUIRE((size > 0 && size <= encoded.size()));
      CHECK(decoded->length == size);
      CHECK(input.starts_with(std::string_view(encoded.data(), size)));
    }
  }
}
