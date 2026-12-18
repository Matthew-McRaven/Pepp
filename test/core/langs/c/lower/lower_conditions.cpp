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
#include "core/compile/ssa/verifier.hpp"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering branches on conditions and joins the value of &&, || and ?:",
          "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  CompileContext ctx(pep10());
  ssa::Module module;
  lower_source(ctx,
               "int f(int a, int b, int c) { return a && (b || !c); }\n"
               "int g(int a, int b) { return !a || b; }\n"
               "int h(int a) { return a ? a > 2 ? 1 : 2 : 3; }\n"
               "int k(int a, int b) { return (a ? b : 0) && b; }\n",
               module);
  REQUIRE(module.functions.size() == 4);
  // The nested || and ! branch to the join block, so no 0 or 1 is compared again. The brif ending ^bb2 jumps to the
  // join block on both outcomes, with different arguments.
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  CHECK(function_text(module, 0) == R"(define @f(%0: i16, %1: i16, %2: i16) -> i16 {
^bb0:
  %3 = alloc 2 {align = 2} : (i16) -> i16
  %4 = alloc 2 {align = 2} : (i16) -> i16
  %5 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %3 : (i16, i16) -> ()
  store %1, %4 : (i16, i16) -> ()
  store %2, %5 : (i16, i16) -> ()
  %6 = load %3 : (i16) -> i16
  brif %6, ^bb1, ^bb3(0)

^bb1:
  %7 = load %4 : (i16) -> i16
  brif %7, ^bb3(1), ^bb2

^bb2:
  %8 = load %5 : (i16) -> i16
  brif %8, ^bb3(0), ^bb3(1)

^bb3(%9: i16):
  ret %9
}
)");
  // '!' on the left operand swaps the targets of its branch.
  CHECK(function_text(module, 1) == R"(define @g(%0: i16, %1: i16) -> i16 {
^bb0:
  %2 = alloc 2 {align = 2} : (i16) -> i16
  %3 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %2 : (i16, i16) -> ()
  store %1, %3 : (i16, i16) -> ()
  %4 = load %2 : (i16) -> i16
  brif %4, ^bb1, ^bb2(1)

^bb1:
  %5 = load %3 : (i16) -> i16
  brif %5, ^bb2(1), ^bb2(0)

^bb2(%6: i16):
  ret %6
}
)");
  // The outer ?: passes the join value of the nested ?: to its own join block.
  CHECK(function_text(module, 2) == R"(define @h(%0: i16) -> i16 {
^bb0:
  %1 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %1 : (i16, i16) -> ()
  %2 = load %1 : (i16) -> i16
  brif %2, ^bb1, ^bb5

^bb1:
  %3 = load %1 : (i16) -> i16
  %4 = cmp.sgt %3, 2 : (i16, i16) -> i16
  brif %4, ^bb2, ^bb3

^bb2:
  jump ^bb4(1)

^bb3:
  jump ^bb4(2)

^bb4(%5: i16):
  jump ^bb6(%5)

^bb5:
  jump ^bb6(3)

^bb6(%6: i16):
  ret %6
}
)");
  // The ?: on the left of the && branches each operand to the targets of the &&.
  CHECK(function_text(module, 3) == R"(define @k(%0: i16, %1: i16) -> i16 {
^bb0:
  %2 = alloc 2 {align = 2} : (i16) -> i16
  %3 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %2 : (i16, i16) -> ()
  store %1, %3 : (i16, i16) -> ()
  %4 = load %2 : (i16) -> i16
  brif %4, ^bb1, ^bb2

^bb1:
  %5 = load %3 : (i16) -> i16
  brif %5, ^bb3, ^bb4(0)

^bb2:
  brif 0, ^bb3, ^bb4(0)

^bb3:
  %6 = load %3 : (i16) -> i16
  brif %6, ^bb4(1), ^bb4(0)

^bb4(%7: i16):
  ret %7
}
)");
}
