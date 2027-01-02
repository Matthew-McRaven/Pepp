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

#include "core/langs/c/lex/constant_integer.hpp"
#include <catch/catch.hpp>
#include <expected>
#include <limits>
#include <string_view>
#include <variant>

TEST_CASE("C integer constants", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();

  SECTION("values and types") {
    using enum IntKind;
    struct Case {
      std::string_view text;
      const DataLayout &layout;
      u64 value;
      std::variant<IntKind, BitIntType> type;
      LangStandard standard = LangStandard::C23;
    };
    const Case cases[] = {
        {"32767", pep, 32767, Int},
        {"32768", pep, 32768, Long},
        {"0x8000", pep, 0x8000, UInt},
        {"32768", rv, 32768, Int},
        {"2147483648", rv, 2147483648, LLong},
        // C89 tries unsigned long before long long for an unsuffixed decimal.
        {"2147483648", rv, 2147483648, ULong, LangStandard::C89},
        {"18446744073709551615u", rv, std::numeric_limits<u64>::max(), ULLong},
        {"0b10", rv, 2, Int, LangStandard::C89},
        {"0b1010'0101u", rv, 0xA5, UInt},
        {"0'17", rv, 15, Int},
        {"0o17", rv, 15, Int},
        // A suffix skips the narrower candidates.
        {"2147483648l", rv, 2147483648, LLong},
        {"0x80000000l", rv, 0x80000000, ULong},
        {"1ul", rv, 1, ULong},
        {"1lu", rv, 1, ULong},
        {"1ull", rv, 1, ULLong},
        {"1llu", rv, 1, ULLong},
        {"0wb", rv, 0, BitIntType{2, false}},
        {"3wb", rv, 3, BitIntType{3, false}},
        {"0uwb", rv, 0, BitIntType{1, true}},
        {"3wbu", rv, 3, BitIntType{2, true}},
        {"18446744073709551615uwb", rv, std::numeric_limits<u64>::max(), BitIntType{64, true}},
    };
    for (const auto &[text, layout, value, type, standard] : cases) {
      CAPTURE(text, layout.arch, standard);
      const auto constant = parse_integer_constant(text, layout, {.std = standard});
      REQUIRE(constant);
      CHECK(constant->value == value);
      CHECK(constant->type == type);
    }
  }

  SECTION("malformed text") {
    using enum IntegerConstantError;
    struct Case {
      std::string_view text;
      IntegerConstantError error;
    };
    constexpr Case cases[] = {
        {"08", InvalidDigits},
        {"1''2", InvalidDigits},
        {"0x'1", InvalidDigits},
        {"1lL", InvalidSuffix},
        {"1lul", InvalidSuffix},
        {"1.5", NotInteger},
        {"18446744073709551616", TooLarge},
        // Without a suffix, a decimal constant has a signed type.
        {"9223372036854775808", TooLarge},
        // A signed _BitInt needs 65 bits to hold 2^63.
        {"9223372036854775808wb", TooLarge},
    };
    for (const auto &[text, error] : cases) {
      CAPTURE(text);
      CHECK(parse_integer_constant(text, rv, {}) == std::unexpected(error));
    }
  }
}
