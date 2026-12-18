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

#include "core/langs/c/lower/lower.hpp"
#include <array>
#include <catch/catch.hpp>
#include <string>
#include "../parse/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "fmt/format.h"

using namespace c_parser_test;

TEST_CASE("C lowering selects operations by signedness and survives a context reset",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view name;
    std::string_view int_class;
  };
  for (const auto &[layout, name, int_class] : {Target{pep10(), "pep10", "i16"}, Target{rv32(), "rv32", "i32"}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_to_ssa(ctx,
                 parse_source(ctx, "int main(void) { return 2 + 3; }\n"
                                   "int m(void) { return +(-8 >> 1) % 3 * 2 / 2 - 1 & 6 ^ 5 | 4; }\n"
                                   "unsigned r(void) { return ~7u / 2u % 4u >> 1; }\n"
                                   "long h(void) { return 1L << (2L + 1L); }\n"
                                   "int c(void) { return (1 < 2) + (3u >= 4u) + !5 + (1L == 2L) + !5L; }\n"),
                 module);
    REQUIRE_FALSE(ctx.has_errors());
    ctx.reset();
    const support::SourceFileTable sources;
    // Both targets classify long as i32. h narrows its shift amount to the i16 Shl takes. c's comparisons yield an int,
    // which is i16 on pep10.
    const auto expected = fmt::format(R"(target {0}

define @main() -> {1} {{
^bb0:
  %0 = add 2, 3 : ({1}, {1}) -> {1}
  ret %0
}}

define @m() -> {1} {{
^bb0:
  %0 = neg 8 : ({1}) -> {1}
  %1 = sar %0, 1 : ({1}, i16) -> {1}
  %2 = rem %1, 3 : ({1}, {1}) -> {1}
  %3 = mul %2, 2 : ({1}, {1}) -> {1}
  %4 = div %3, 2 : ({1}, {1}) -> {1}
  %5 = sub %4, 1 : ({1}, {1}) -> {1}
  %6 = and %5, 6 : ({1}, {1}) -> {1}
  %7 = xor %6, 5 : ({1}, {1}) -> {1}
  %8 = or %7, 4 : ({1}, {1}) -> {1}
  ret %8
}}

define @r() -> {1} {{
^bb0:
  %0 = xor 7, -1 : ({1}, {1}) -> {1}
  %1 = udiv %0, 2 : ({1}, {1}) -> {1}
  %2 = urem %1, 4 : ({1}, {1}) -> {1}
  %3 = shr %2, 1 : ({1}, i16) -> {1}
  ret %3
}}

define @h() -> i32 {{
^bb0:
  %0 = add 2, 1 : (i32, i32) -> i32
  %1 = trunc %0 : (i32) -> i16
  %2 = shl 1, %1 : (i32, i16) -> i32
  ret %2
}}

define @c() -> {1} {{
^bb0:
  %0 = cmp.slt 1, 2 : ({1}, {1}) -> {1}
  %1 = cmp.uge 3, 4 : ({1}, {1}) -> {1}
  %2 = add %0, %1 : ({1}, {1}) -> {1}
  %3 = cmp.eq 5, 0 : ({1}, {1}) -> {1}
  %4 = add %2, %3 : ({1}, {1}) -> {1}
  %5 = cmp.eq 1, 2 : (i32, i32) -> {1}
  %6 = add %4, %5 : ({1}, {1}) -> {1}
  %7 = cmp.eq 5, 0 : (i32, i32) -> {1}
  %8 = add %6, %7 : ({1}, {1}) -> {1}
  ret %8
}}
)",
                                     name, int_class);
    CHECK(ssa::to_string(module, sources) == expected);

    ssa::Module unlowered;
    lower_to_ssa(ctx, parse_source(ctx, "int main(void) { return 2 && 3; }\n"), unlowered);
    const std::array<std::string, 1> messages{"sorry, unimplemented: lowering this expression"};
    check_messages(ctx, messages);
    CHECK(unlowered.functions.empty());
  }
}
