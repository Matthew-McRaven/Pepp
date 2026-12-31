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

#include "core/ds/unicode/utf.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <stdexcept>
#include <string>
#include <string_view>

TEST_CASE("UTF-8 and UTF-16 codecs", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  using namespace pepp::bts;
  using namespace std::string_view_literals;
  struct Case {
    char32_t code_point;
    std::string_view utf8;
    std::u16string_view utf16;
  };
  // The first and last code point of each UTF-8 length, and the neighbors of the surrogates.
  static constexpr Case cases[] = {
      {0, "\0"sv, u"\0"sv},
      {0x7F, "\x7F", u"\x7F"},
      {0x80, "\xC2\x80", u"\x80"},
      {0x7FF, "\xDF\xBF", u"\x7FF"},
      {0x800, "\xE0\xA0\x80", u"\x800"},
      {0xD7FF, "\xED\x9F\xBF", u"\xD7FF"},
      {0xE000, "\xEE\x80\x80", u"\xE000"},
      {0xFFFF, "\xEF\xBF\xBF", u"\xFFFF"},
      {0x10000, "\xF0\x90\x80\x80", u"\xD800\xDC00"},
      {0x10FFFF, "\xF4\x8F\xBF\xBF", u"\xDBFF\xDFFF"},
  };
  for (const Case &c : cases) {
    CAPTURE(static_cast<u32>(c.code_point));
    std::string text;
    append_utf8(text, c.code_point);
    CHECK(text == c.utf8);
    CHECK(std::ranges::equal(encode_utf16(c.code_point).view(), c.utf16));
    const auto decoded = decode_utf8(text + "x");
    REQUIRE(decoded.has_value());
    CHECK(decoded->code_point == c.code_point);
    CHECK(decoded->length == c.utf8.size());
  }

  // A lone continuation byte, truncated, overlong, a surrogate, above U+10FFFF, and a lead byte for five bytes.
  for (const auto text : {""sv, "\x80"sv, "\xC2"sv, "\xC0\xAF"sv, "\xE0\x80\xAF"sv, "\xED\xA0\x80"sv,
                          "\xF4\x90\x80\x80"sv, "\xF8\x88\x80\x80\x80"sv})
    CHECK_FALSE(decode_utf8(text).has_value());
  for (const char32_t code_point : {0xD800, 0xDFFF, 0x110000}) {
    CHECK_THROWS_AS(encode_utf8(code_point), std::logic_error);
    CHECK_THROWS_AS(encode_utf16(code_point), std::logic_error);
  }
}
