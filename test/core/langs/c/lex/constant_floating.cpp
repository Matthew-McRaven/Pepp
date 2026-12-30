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

#include "core/langs/c/lex/constant_floating.hpp"
#include <array>
#include <catch/catch.hpp>
#include <limits>
#include <string_view>

TEST_CASE("C floating constants take their type and rounding from the suffix and target",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using enum FloatingConstantErrorCode;
  const CompileOptions c23;
  CompileOptions c17;
  c17.std = LangStandard::C17;

  SECTION("values and suffixes") {
    struct Case {
      std::string_view text;
      double value;
      BuiltinKind kind;
    };
    // A float suffix rounds to binary32, so 0.1f is not 0.1. A value below the format rounds to zero, but a subnormal
    // stays.
    const std::array cases{
        Case{"1.5", 1.5, BuiltinKind::Double},
        Case{".5", 0.5, BuiltinKind::Double},
        Case{"5.", 5.0, BuiltinKind::Double},
        Case{"1E-2", 0.01, BuiltinKind::Double},
        Case{"0.1f", static_cast<double>(0.1f), BuiltinKind::Float},
        Case{"2.5L", 2.5, BuiltinKind::LongDouble},
        Case{"0x1.8p1", 3.0, BuiltinKind::Double},
        Case{"0X.8P0F", 0.5, BuiltinKind::Float},
        Case{"1'000.5'0", 1000.5, BuiltinKind::Double},
        Case{"1e-400", 0.0, BuiltinKind::Double},
        Case{"0x1p-2000", 0.0, BuiltinKind::Double},
        Case{"1e-50f", 0.0, BuiltinKind::Float},
        Case{"0x1p-1074", std::numeric_limits<double>::denorm_min(), BuiltinKind::Double},
        Case{"0x1p-149f", std::numeric_limits<float>::denorm_min(), BuiltinKind::Float},
    };
    for (const auto &[text, value, kind] : cases) {
      CAPTURE(text);
      const auto constant = parse_floating_constant(text, rv32_data_layout(), c23);
      REQUIRE(constant);
      CHECK(constant->value == value);
      CHECK(constant->kind == kind);
    }
  }

  SECTION("the layout picks the format") {
    auto layout = pep10_data_layout();
    layout.double_t = {4, 4};
    CHECK(parse_floating_constant("0.1", layout, c23)->value == static_cast<double>(0.1f));
    layout.ldouble_t = {16, 16};
    CHECK(parse_floating_constant("1.0L", layout, c23).error().code == UnsupportedFormat);
  }

  SECTION("malformed text reports where it goes wrong") {
    const auto layout = pep10_data_layout();
    const auto error = [&](std::string_view text, const CompileOptions &options) {
      const auto constant = parse_floating_constant(text, layout, options);
      REQUIRE_FALSE(constant);
      return constant.error();
    };
    // An invalid suffix reports its own offset. A decimal constant needs a point or an exponent, and a
    // separator is a C23 feature.
    CHECK(error("1.5x", c23).code == InvalidSuffix);
    CHECK(error("1.5x", c23).offset == 3);
    for (const std::string_view text : {"1f", "0x1.8", "1e+", "1.5.2", "0x.p1"})
      CHECK(error(text, c23).code == InvalidDigits);
    CHECK(error("1'000.5", c17).code == InvalidDigits);
    CHECK(error("1e999", c23).code == OutOfRange);
    CHECK(error("1e39f", c23).code == OutOfRange);
    CHECK(parse_floating_constant("1e39", layout, c23));
  }
}
