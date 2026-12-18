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

TEST_CASE("C lowering branches for if and while", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  CompileContext ctx(pep10());
  ssa::Module module;
  lower_source(ctx,
               "int w(int c) { while (c) { if (c > 2) continue; if (c < 0) break; c = c - 1; } return c; }\n"
               "int g(int a) { int r; if (a) r = 1; else r = 2; return r; }\n"
               "int u(int c) { int x; while (c) { int y = x; x = 1; } return 0; }\n",
               module);
  REQUIRE(module.functions.size() == 3);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // 'continue' and the end of the body jump to the header, and 'break' jumps to the end block, which is entered last.
  // Only verify_ssa checks the 'else' in g.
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

  // x is live into the loop header from the entry and from the body, so the header gets one block parameter. y is never
  // loaded, so it adds none.
  ssa::Function &u = *module.functions[2];
  CHECK(ssa::promote(u, module).empty());
  ssa::build_ssa(u);
  CHECK(ssa::verify_ssa(u, module).empty());
  CHECK(u.blocks[1]->params.size() == 1);
}
