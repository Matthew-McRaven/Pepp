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
#include <string>
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering applies compound assignment and increment in the computation types",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view int_class;
    // The expected text of k. Empty on rv32, whose sub-word conversions the first case checks.
    std::string_view k;
  };
  constexpr std::string_view pep10_k = R"(define @k(%0: s8, %1: i16) -> i16 {
^bb0:
  %2 = alloc 1 {align = 1} : (i16) -> i16
  %3 = alloc 2 {align = 2} : (i16) -> i16
  %4 = alloc 2 {align = 2} : (i16) -> i16
  store.i8 %0, %2 : (i16, i16) -> ()
  store %1, %3 : (i16, i16) -> ()
  %5 = load.s8 %2 : (i16) -> i16
  %6 = add %5, 300 : (i16, i16) -> i16
  %7 = ext.s8 %6 : (i16) -> i16
  store.i8 %7, %2 : (i16, i16) -> ()
  %8 = load %3 : (i16) -> i16
  %9 = add %8, 1 : (i16, i16) -> i16
  store %9, %3 : (i16, i16) -> ()
  store %8, %4 : (i16, i16) -> ()
  %10 = load.s8 %2 : (i16) -> i16
  %11 = load %4 : (i16) -> i16
  %12 = add %10, %11 : (i16, i16) -> i16
  %13 = load %3 : (i16) -> i16
  %14 = sub %13, 1 : (i16, i16) -> i16
  store %14, %3 : (i16, i16) -> ()
  %15 = add %12, %14 : (i16, i16) -> i16
  ret %15
}
)";
  for (const auto &[layout, int_class, k] : {Target{pep10(), "i16", pep10_k}, Target{rv32(), "i32", {}}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int k(char c, int i) { c += 300; int j = i++; return c + j + --i; }\n"
                 "int s(int x, long long n) { x <<= n; return x; }\n",
                 module);
    REQUIRE(module.functions.size() == 2);
    if (!k.empty()) CHECK(function_text(module, 0) == k);
    // A long long shift amount narrows to the class of int that Shl takes.
    const unsigned bytes = layout.int_t.size;
    CHECK(function_text(module, 1) == fmt::format(R"(define @s(%0: {0}, %1: i64) -> {0} {{
^bb0:
  %2 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %3 = alloc 8 {{align = {2}}} : ({0}) -> {0}
  store %0, %2 : ({0}, {0}) -> ()
  store %1, %3 : (i64, {0}) -> ()
  %4 = load %3 : ({0}) -> i64
  %5 = trunc %4 : (i64) -> {0}
  %6 = load %2 : ({0}) -> {0}
  %7 = shl %6, %5 : ({0}, {0}) -> {0}
  store %7, %2 : ({0}, {0}) -> ()
  %8 = load %2 : ({0}) -> {0}
  ret %8
}}
)",
                                                  int_class, bytes,
                                                  unsigned{layout.llong_t.align}));
  }
}
