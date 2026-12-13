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
#include <initializer_list>
#include <optional>
#include <random>
#include <string_view>
#include "core/langs/c/lex/escape.hpp"

TEST_CASE("C extended identifier code points", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::c::is_extended_ident_continue;
  using pepp::tc::c::is_extended_ident_start;

  CHECK(is_extended_ident_start(U'\u03B1'));
  CHECK(is_extended_ident_start(U'\u221E'));
  CHECK(!is_extended_ident_start(U'\u0301'));
  CHECK(!is_extended_ident_start(U'\u00B2'));

  for (const auto code_point : {U'\u03B1', U'\u221E', U'\u0301', U'\u00B2'}) {
    CAPTURE(static_cast<u32>(code_point));
    CHECK(is_extended_ident_continue(code_point));
  }
}

TEST_CASE("C literal element reader", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::c::LiteralElement;
  using pepp::tc::c::read_source_element;

  SECTION("classifies source characters and escapes") {
    using enum LiteralElement::Kind;
    struct Case {
      std::string_view text;
      LiteralElement::Kind kind;
      std::optional<u32> value = std::nullopt;
    };
    constexpr Case cases[] = {
        {"\xCE\xB1", Source, 0x3B1},
        {std::string_view("\0", 1), Source, 0},
        {"\\x41", Escape, 0x41},
        {"\\u0041", Ucn, 0x41},
        {"\\\"", Escape, '"'},
        {"\xC2", BadSource},
        {"\\x", BadEscape},
    };
    for (const auto &[text, kind, value] : cases) {
      CAPTURE(text);
      auto rest = text;
      const auto element = read_source_element(rest, '"');
      REQUIRE(element);
      CHECK(element->kind == kind);
      if (value) CHECK(element->value == *value);
      CHECK(element->text == text);
      CHECK(rest.empty());
    }
  }

  SECTION("consumes a prefix up to the literal boundary") {
    const auto check = [](std::string_view input) {
      for (const char quote : {'"', '\''}) {
        CAPTURE(input, quote);
        auto rest = input;
        const auto element = read_source_element(rest, quote);
        const bool at_boundary = input.empty() || input.front() == '\n' || input.front() == quote;
        REQUIRE(element.has_value() == !at_boundary);
        if (element) {
          REQUIRE_FALSE(element->text.empty());
          REQUIRE(static_cast<const void *>(element->text.data()) == static_cast<const void *>(input.data()));
          REQUIRE(input.starts_with(element->text));
        }
        CHECK(rest == input.substr(element ? element->text.size() : 0));
      }
    };

    constexpr std::string_view seeds[] = {
        "", "\"", "'", "\n", "\\", "\\\"", "\\'", "\xE2\x82", std::string_view("\0x", 2), "\\u{41", "\\x{41", "\\\n",
    };
    for (const auto seed : seeds) check(seed);

    std::mt19937 random(0);
    std::array<char, 8> bytes{};
    for (std::size_t sample = 0; sample < 4096; ++sample) {
      for (auto &byte : bytes) byte = static_cast<char>(random());
      check(std::string_view(bytes.data(), sample % (bytes.size() + 1)));
    }
  }
}
