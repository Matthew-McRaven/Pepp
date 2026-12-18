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
#include "core/compile/ssa/transforms/build_ssa.hpp"
#include "core/compile/ssa/transforms/promote.hpp"
#include "core/compile/ssa/verifier.hpp"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering branches for if and loops", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  CompileContext ctx(pep10());
  ssa::Module module;
  lower_source(ctx,
               "int w(int c) { while (c) { if (c > 2) continue; if (c < 0) break; c = c - 1; } return c; }\n"
               "int g(int a) { int r; if (a) r = 1; else r = 2; return r; }\n"
               "int u(int c) { int x; while (c) { int y = x; x = 1; } return 0; }\n"
               "int s(int n) { int t = 0; for (int i = 0; i < n; i = i + 1) { if (i > 2) continue; t = t + i; }\n"
               "  return t; }\n"
               "int f(int c) { for (;;) { if (c) break; c = c + 1; } return c; }\n"
               "int d(int c) { do { if (c > 2) continue; c = c - 1; } while (c); return c; }\n",
               module);
  REQUIRE(module.functions.size() == 6);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // 'continue' and the end of the body jump to the header, and 'break' jumps to the end block, which is entered last.
  // Only verify_ssa checks the 'else' in g and the 'for' without a condition or increment in f.
  CHECK(function_text(module, 0) == R"(define @w(%0: i16) -> i16 {
^bb0:
  %1 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %1 : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %2 = load %1 : (i16) -> i16
  brif %2, ^bb2, ^bb7

^bb2:
  %3 = load %1 : (i16) -> i16
  %4 = cmp.sgt %3, 2 : (i16, i16) -> i16
  brif %4, ^bb3, ^bb4

^bb3:
  jump ^bb1

^bb4:
  %5 = load %1 : (i16) -> i16
  %6 = cmp.slt %5, 0 : (i16, i16) -> i16
  brif %6, ^bb5, ^bb6

^bb5:
  jump ^bb7

^bb6:
  %7 = load %1 : (i16) -> i16
  %8 = sub %7, 1 : (i16, i16) -> i16
  store %8, %1 : (i16, i16) -> ()
  jump ^bb1

^bb7:
  %9 = load %1 : (i16) -> i16
  ret %9
}
)");

  // A 'continue' in the body jumps to the increment block, which jumps to the header. The entry block holds the
  // declaration of i.
  CHECK(function_text(module, 3) == R"(define @s(%0: i16) -> i16 {
^bb0:
  %1 = alloc 2 {align = 2} : (i16) -> i16
  %2 = alloc 2 {align = 2} : (i16) -> i16
  %3 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %1 : (i16, i16) -> ()
  store 0, %2 : (i16, i16) -> ()
  store 0, %3 : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %4 = load %3 : (i16) -> i16
  %5 = load %1 : (i16) -> i16
  %6 = cmp.slt %4, %5 : (i16, i16) -> i16
  brif %6, ^bb2, ^bb6

^bb2:
  %7 = load %3 : (i16) -> i16
  %8 = cmp.sgt %7, 2 : (i16, i16) -> i16
  brif %8, ^bb3, ^bb4

^bb3:
  jump ^bb5

^bb4:
  %9 = load %2 : (i16) -> i16
  %10 = load %3 : (i16) -> i16
  %11 = add %9, %10 : (i16, i16) -> i16
  store %11, %2 : (i16, i16) -> ()
  jump ^bb5

^bb5:
  %12 = load %3 : (i16) -> i16
  %13 = add %12, 1 : (i16, i16) -> i16
  store %13, %3 : (i16, i16) -> ()
  jump ^bb1

^bb6:
  %14 = load %2 : (i16) -> i16
  ret %14
}
)");

  // A 'continue' in a 'do' jumps to the condition block.
  CHECK(function_text(module, 5) == R"(define @d(%0: i16) -> i16 {
^bb0:
  %1 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %1 : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %2 = load %1 : (i16) -> i16
  %3 = cmp.sgt %2, 2 : (i16, i16) -> i16
  brif %3, ^bb2, ^bb3

^bb2:
  jump ^bb4

^bb3:
  %4 = load %1 : (i16) -> i16
  %5 = sub %4, 1 : (i16, i16) -> i16
  store %5, %1 : (i16, i16) -> ()
  jump ^bb4

^bb4:
  %6 = load %1 : (i16) -> i16
  brif %6, ^bb1, ^bb5

^bb5:
  %7 = load %1 : (i16) -> i16
  ret %7
}
)");

  // x is live into the loop header from the entry and from the body, so the header gets one block parameter. y is never
  // loaded, so it adds none.
  ssa::Function &u = *module.functions[2];
  CHECK(ssa::promote(u, module).empty());
  ssa::build_ssa(u);
  CHECK(ssa::verify_ssa(u, module).empty());
  CHECK(u.blocks[1]->params.size() == 1);
}
