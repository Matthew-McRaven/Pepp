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

#include "core/ds/utf8.hpp"
#include <array>
#include <catch/catch.hpp>

TEST_CASE("UTF-8 codec and XID classification", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;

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

  SECTION("classifies ASCII, Unicode, and C23 math identifier code points") {
    CHECK(is_xid_start(U'a'));
    CHECK(is_xid_start(U'Z'));
    CHECK(is_xid_start(U'\u03B1'));
    CHECK(is_xid_start(U'\u221E'));
    CHECK(!is_xid_start(U'0'));
    CHECK(!is_xid_start(U'_'));
    CHECK(!is_xid_start(U' '));

    CHECK(is_xid_continue(U'a'));
    CHECK(is_xid_continue(U'0'));
    CHECK(is_xid_continue(U'_'));
    CHECK(is_xid_continue(U'\u00B2'));
    CHECK(is_xid_continue(U'\u0301'));
    CHECK(!is_xid_continue(U'+'));
    CHECK(!is_xid_continue(U' '));
  }
}
