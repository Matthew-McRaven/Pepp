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

TEST_CASE("C lowering branches on conditions and joins the value of && and ||",
          "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  CompileContext ctx(pep10());
  ssa::Module module;
  lower_source(ctx,
               "int f(int a, int b, int c) { return a && (b || !c); }\n"
               "int g(int a, int b) { return !a || b; }\n",
               module);
  REQUIRE(module.functions.size() == 2);
  // The nested || and ! branch to the join block, so no 0 or 1 is compared again. The brif ending ^bb2 jumps to the join
  // block on both outcomes, with different arguments.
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
}
