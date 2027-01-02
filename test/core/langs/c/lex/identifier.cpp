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

#include <catch/catch.hpp>
#include <string_view>
#include "core/langs/c/lex/identifier.hpp"

TEST_CASE("C identifier scanning", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  struct Case {
    std::string_view text;
    std::size_t length;
    bool valid = true;
    bool has_ucn = false;
    std::string_view invalid_ucn = {};
  };
  constexpr Case cases[] = {
      {"", 0},
      {"+name", 0},
      {"1name", 0},
      {"a$b+", 3},
      {"\xCC\x81x!", 3, false},
      {"x\xCC\x81!", 3},
      {"\xE2\x88\x9Ex!", 4, false},
      {"x\xE2\x88\x9E!", 4, false},
      {"x\xC2y!", 3, false},
      {"x\\u03B1!", 7, true, true},
      {"\xCE\xB1x!", 3},
      {"x\xCE\xB1!", 3},
      {"x\\uD800y!", 8, false, true},
      {"x\\u0041\\u0024!", 13, false, true, "\\u0041"},
      {"\\u0300x!", 7, false, true},
  };
  for (const auto &[text, length, valid, has_ucn, invalid_ucn] : cases) {
    CAPTURE(text);
    const auto ident = scan_identifier(text);
    CHECK(ident.length == length);
    CHECK(ident.valid == valid);
    CHECK(ident.has_ucn == has_ucn);
    CHECK(ident.invalid_ucn == invalid_ucn);
  }
}

TEST_CASE("C identifier UCN expansion", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using pepp::tc::c::expand_ucns;
  using namespace std::string_view_literals;

  CHECK(expand_ucns("x\xCE\xB1\\uD800\\u03B1\\u{41") == "x\xCE\xB1\\uD800\xCE\xB1\\u{41");
  CHECK(expand_ucns("\\u0000\\U0001F600") == "\0\xF0\x9F\x98\x80"sv);
}
