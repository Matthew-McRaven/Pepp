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
#include <initializer_list>
#include <limits>
#include <string_view>
#include <variant>
#include "core/langs/c/lex/literal_int.hpp"

TEST_CASE("C integer literal typing across IP16L32 and ILP32", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  const auto pep = pep10_data_layout();
  const auto rv = rv32_data_layout();
  const CompileOptions c23;
  CompileOptions c89;
  c89.std = CStd::C89;

  auto p1 = parse_int_literal("32767", pep, c23);
  REQUIRE(p1);
  CHECK(p1->value == 32767);
  CHECK(std::get<IntKind>(p1->type) == IntKind::Int);

  auto p2 = parse_int_literal("32768", pep, c23);
  REQUIRE(p2);
  CHECK(std::get<IntKind>(p2->type) == IntKind::Long);

  auto p3 = parse_int_literal("0x8000", pep, c23);
  REQUIRE(p3);
  CHECK(std::get<IntKind>(p3->type) == IntKind::UInt);

  auto r1 = parse_int_literal("32768", rv, c23);
  REQUIRE(r1);
  CHECK(std::get<IntKind>(r1->type) == IntKind::Int);

  auto r2 = parse_int_literal("2147483648", rv, c23);
  REQUIRE(r2);
  CHECK(std::get<IntKind>(r2->type) == IntKind::LLong);

  auto bin = parse_int_literal("0b1010'0101u", rv, c23);
  REQUIRE(bin);
  CHECK(bin->value == 0xA5);
  CHECK(std::get<IntKind>(bin->type) == IntKind::UInt);

  CHECK(parse_int_literal("0b10", rv, c89));
  CHECK(parse_int_literal("08", rv, c23) == std::unexpected(IntLiteralError::InvalidDigits));
  CHECK(parse_int_literal("1''2", rv, c23) == std::unexpected(IntLiteralError::InvalidDigits));
  CHECK(parse_int_literal("1lL", rv, c23) == std::unexpected(IntLiteralError::InvalidSuffix));
  CHECK(parse_int_literal("1.5", rv, c23) == std::unexpected(IntLiteralError::NotInteger));
  CHECK(parse_int_literal("18446744073709551616", rv, c23) == std::unexpected(IntLiteralError::TooLarge));
  for (auto text : {"1ul", "1lu", "1ull", "1llu", "1uwb", "1wbu"}) CHECK(parse_int_literal(text, rv, c23));

  // A suffix skips the narrower candidates.
  auto long_decimal = parse_int_literal("2147483648l", rv, c23);
  REQUIRE(long_decimal);
  CHECK(std::get<IntKind>(long_decimal->type) == IntKind::LLong);
  auto long_hex = parse_int_literal("0x80000000l", rv, c23);
  REQUIRE(long_hex);
  CHECK(std::get<IntKind>(long_hex->type) == IntKind::ULong);

  // C89 promotes an unsuffixed decimal to unsigned long before long long.
  auto c89_decimal = parse_int_literal("2147483648", rv, c89);
  REQUIRE(c89_decimal);
  CHECK(std::get<IntKind>(c89_decimal->type) == IntKind::ULong);

  const auto bit_int_type = [&](std::string_view text) {
    auto lit = parse_int_literal(text, rv, c23);
    REQUIRE(lit);
    return std::get<BitIntType>(lit->type);
  };
  CHECK(bit_int_type("3wb") == BitIntType{3, false});
  CHECK(bit_int_type("3uwb") == BitIntType{2, true});
  CHECK(bit_int_type("0wb") == BitIntType{2, false});
  CHECK(bit_int_type("0uwb") == BitIntType{1, true});

  const auto max_magnitude_literal = parse_int_literal("18446744073709551615uwb", rv, c23);
  REQUIRE(max_magnitude_literal);
  CHECK(max_magnitude_literal->value == std::numeric_limits<u64>::max());
  // A signed _BitInt needs 65 bits to hold 2^63.
  CHECK(parse_int_literal("9223372036854775808wb", rv, c23) == std::unexpected(IntLiteralError::TooLarge));
  CHECK(parse_int_literal("18446744073709551616wb", rv, c23) == std::unexpected(IntLiteralError::TooLarge));
}

TEST_CASE("C integer literal separators, suffixes, and decimal fallback", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  const auto rv = rv32_data_layout();
  const CompileOptions c23;
  CHECK(!parse_int_literal("1lul", rv, c23));
  CHECK(!parse_int_literal("1LuL", rv, c23));
  CHECK(!parse_int_literal("0x'1", rv, c23));

  auto oct = parse_int_literal("0'17", rv, c23);
  REQUIRE(oct);
  CHECK(oct->value == 15);

  CHECK(parse_int_literal("0o17", rv, c23));
  CHECK(parse_int_literal("10wb", rv, c23));
  CHECK(parse_int_literal("10uwb", rv, c23));

  // slimcc and GCC fall back to unsigned long long when no signed type fits a decimal literal.
  auto unsigned_decimal = parse_int_literal("18446744073709551615", rv, c23);
  REQUIRE(unsigned_decimal);
  CHECK(std::get<IntKind>(unsigned_decimal->type) == IntKind::ULLong);
}
