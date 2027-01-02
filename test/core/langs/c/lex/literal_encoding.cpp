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
#include <expected>
#include <string_view>
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/c/lex/literal_encoding.hpp"

TEST_CASE("C character constant reader", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using enum LexError;
  using enum LiteralEncoding;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();

  struct Case {
    std::string_view body;
    const DataLayout &layout;
    std::expected<u64, LexError> value;
    LiteralEncoding encoding = None;
    std::string_view remaining = "next";
  };
  const Case cases[] = {
      {"\\x80'next", pep, 0x80},
      {"\\x80'next", rv, 0x80},
      {"\\u00FF'next", pep, std::unexpected(CharTooLarge)},
      {"ab'next", pep, 0x6162},
      {"ab'next", rv, 0x6162},
      {"abc'next", pep, std::unexpected(InvalidChar)},
      {"abcde'next", rv, std::unexpected(InvalidChar)},
      {"\\0'next", rv, 0},
      {"\xC3\xA9'next", rv, std::unexpected(CharTooLarge)},
      {"\\xFF'next", pep, 0xFF, Utf8},
      {"\\xFF'next", rv, 0xFF, Utf8},
      {"\\u0080'next", pep, std::unexpected(CharTooLarge), Utf8},
      {"\\u0080'next", rv, std::unexpected(CharTooLarge), Utf8},
      {"\xC3\xA9'next", pep, std::unexpected(CharTooLarge), Utf8},
      {"\xC3\xA9'next", rv, std::unexpected(CharTooLarge), Utf8},
      {"\\U0001F600'next", rv, std::unexpected(CharTooLarge), Utf16},
      {"\\x10000'next", rv, std::unexpected(InvalidChar), Utf16},
      {"'next", rv, std::unexpected(EmptyChar)},
      {"\nnext", rv, std::unexpected(EmptyChar), None, "\nnext"},
      {"\\x'next", rv, std::unexpected(InvalidChar)},
      {"\\q'next", rv, std::unexpected(UnknownEscape)},
      {"\\x\nnext", rv, std::unexpected(UnterminatedChar), None, "\nnext"},
      {"", rv, std::unexpected(UnterminatedChar), None, ""},
  };
  for (auto [body, layout, expected, encoding, remaining] : cases) {
    CAPTURE(body, encoding, layout.arch);
    CHECK(read_char_value(body, encoding, layout) == expected);
    CHECK(body == remaining);
  }
}

TEST_CASE("C string literal reader", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using namespace std::string_view_literals;
  using enum LiteralEncoding;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();
  auto wide = rv;
  wide.wchar_type = IntKind::LLong;
  pepp::bts::ObjectArena arena;

  struct Case {
    std::string_view body;
    const DataLayout &layout;
    std::expected<std::string_view, LexError> decoded;
    LiteralEncoding encoding = None;
    std::string_view remaining = "next";
  };
  const Case cases[] = {
      {"\"next", rv, ""sv},
      {"A\\0B\"next", rv, "A\0B"sv},
      {"\\o{101}\\x{42}\\103\\u{E9}\"next", rv, "ABC\xC3\xA9"sv},
      {"\xC2\"next", rv, "\xC2"sv},
      {"\xC2\"next", rv, std::unexpected(LexError::InvalidString), Wide},
      {"A\"next", pep, "\x00\x00\x00\x41"sv, Utf32},
      {"A\"next", rv, "\x41\x00\x00\x00"sv, Utf32},
      {"\\x12345678\"next", wide, "\x78\x56\x34\x12\x00\x00\x00\x00"sv, Wide},
      {"\\U0001F600\"next", pep, "\xD8\x3D\xDE\x00"sv, Utf16},
      {"\\U0001F600\"next", rv, "\x3D\xD8\x00\xDE"sv, Utf16},
      {"\\x10000\"next", rv, std::unexpected(LexError::InvalidString), Utf16},
      {"a\\qb\\x\"next", rv, std::unexpected(LexError::UnknownEscape)},
      {"\\x\nnext", rv, std::unexpected(LexError::UnterminatedString), None, "\nnext"},
      {"open", rv, std::unexpected(LexError::UnterminatedString), None, ""},
  };
  for (auto [body, layout, expected, encoding, remaining] : cases) {
    CAPTURE(body, encoding, layout.arch);
    CHECK(read_string_value(body, encoding, layout, arena) == expected);
    CHECK(body == remaining);
  }
}
