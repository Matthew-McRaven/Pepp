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
    // Expected text of n and t, whose conversions depend on the width of int.
    std::string_view conversions;
  };
  constexpr std::string_view pep10_conversions = R"(define @n() -> s8 {
^bb0:
  %0 = ext.s8 300 : (i16) -> i16
  %1 = neg 1 : (i16) -> i16
  %2 = ext.u8 %1 : (i16) -> i16
  %3 = add %0, %2 : (i16, i16) -> i16
  %4 = cmp.ne 2, 0 : (i16, i16) -> i16
  %5 = add %3, %4 : (i16, i16) -> i16
  %6 = ext.s8 %5 : (i16) -> i16
  ret %6
}

define @t() -> i16 {
^bb0:
  %0 = neg 1 : (i16) -> i16
  %1 = ext.s16 %0 : (i16) -> i32
  %2 = add %1, 70000 : (i32, i32) -> i32
  %3 = trunc %2 : (i32) -> i16
  ret %3
}
)";
  constexpr std::string_view rv32_conversions = R"(define @n() -> s8 {
^bb0:
  %0 = trunc 300 : (i32) -> i16
  %1 = ext.s8 %0 : (i16) -> i16
  %2 = ext.s16 %1 : (i16) -> i32
  %3 = neg 1 : (i32) -> i32
  %4 = trunc %3 : (i32) -> i16
  %5 = ext.u8 %4 : (i16) -> i16
  %6 = ext.u16 %5 : (i16) -> i32
  %7 = add %2, %6 : (i32, i32) -> i32
  %8 = cmp.ne 2, 0 : (i32, i32) -> i16
  %9 = ext.u16 %8 : (i16) -> i32
  %10 = add %7, %9 : (i32, i32) -> i32
  %11 = trunc %10 : (i32) -> i16
  %12 = ext.s8 %11 : (i16) -> i16
  ret %12
}

define @t() -> i32 {
^bb0:
  %0 = neg 1 : (i32) -> i32
  %1 = add %0, 70000 : (i32, i32) -> i32
  ret %1
}
)";
  for (const auto &[layout, name, int_class, conversions] :
       {Target{pep10(), "pep10", "i16", pep10_conversions}, Target{rv32(), "rv32", "i32", rv32_conversions}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_to_ssa(ctx,
                 parse_source(ctx, "int main(void) { return 2 + 3; }\n"
                                   "int m(void) { return +(-8 >> 1) % 3 * 2 / 2 - 1 & 6 ^ 5 | 4; }\n"
                                   "unsigned r(void) { return ~7u / 2u % 4u >> 1; }\n"
                                   "long h(void) { return 1L << (2L + 1L); }\n"
                                   "int c(void) { return (1 < 2) + (3u >= 4u) + !5 + (1L == 2L) + !5L; }\n"
                                   "signed char n(void) { return (signed char)300 + (unsigned char)-1 +\n"
                                   "                             (unsigned char)(_Bool)2; }\n"
                                   "int t(void) { return (long)-1 + 70000L; }\n"),
                 module);
    REQUIRE_FALSE(ctx.has_errors());
    ctx.reset();
    const support::SourceFileTable sources;
    // Both targets classify long as i32. h narrows its shift amount to the i16 Shl takes. c's comparisons yield an int,
    // which is i16 on pep10. The (unsigned char)(_Bool)2 in n gets no extension after its cast, since u8 holds every
    // _Bool.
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

{2})",
                                     name, int_class, conversions);
    CHECK(ssa::to_string(module, sources) == expected);

    ssa::Module unlowered;
    lower_to_ssa(ctx, parse_source(ctx, "int main(void) { return 2 && 3; }\n"), unlowered);
    const std::array<std::string, 1> messages{"sorry, unimplemented: lowering this expression"};
    check_messages(ctx, messages);
    CHECK(unlowered.functions.empty());
  }
}
