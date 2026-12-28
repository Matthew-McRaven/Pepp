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

#include <algorithm>
#include <catch/catch.hpp>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"

using namespace c_parser_test;

TEST_CASE("C parser diagnoses invalid numeric constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int fs = 1.5x; double fo = 1e999; int fe = 1.5e+; int big = 99999999999999999999;\n");
  // The parser declares each object before reading its initializer, so an invalid initializer keeps its object.
  REQUIRE(unit.declarations.size() == 4);
  // A message quotes a number as written.
  check_messages(ctx, to_string(InvalidFloatSuffix, "x"), to_string(FloatOutOfRange, "1e999"),
                 to_string(InvalidNumber, "1.5e+"), to_string(InvalidNumber, "99999999999999999999"));
  // The diagnostic for an invalid suffix covers only the suffix.
  const auto suffix = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == to_string(InvalidFloatSuffix, "x"); });
  REQUIRE(suffix != ctx.diagnostics().end());
  CHECK(suffix->first.span.upper().column - suffix->first.span.lower().column == 1);
}

TEST_CASE("C parser rejects mixed string prefixes and unencodable literals",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  check_messages("unsigned a = sizeof(u\"a\" U\"b\"); unsigned b = sizeof(\"\xC2\" L\"c\");\n", MixedStringPrefixes,
                 UnconvertibleString);
}
