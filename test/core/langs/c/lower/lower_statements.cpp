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
               "int d(int c) { do { if (c > 2) continue; c = c - 1; } while (c); return c; }\n"
               "int l(int n) { int s = 0; top: if (n <= 0) goto done; s += n; n -= 1; goto top;\n"
               "  done: return s; }\n",
               module);
  REQUIRE(module.functions.size() == 7);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // 'continue' and the end of the body jump to the header, and 'break' jumps to the end block, which is entered last.
  // Only verify_ssa checks the 'else' in g and the 'for' without a condition or increment in f.
  CHECK(function_text(module, 0) == R"(define @w(%c: i16) -> i16 {
^bb0:
  %c.addr = alloc 2 {align = 2} : (i16) -> i16
  store %c, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %c.addr : (i16) -> i16
  brif %0, ^bb2, ^bb7

^bb2:
  %1 = load %c.addr : (i16) -> i16
  %2 = cmp.sgt %1, 2 : (i16, i16) -> i16
  brif %2, ^bb3, ^bb4

^bb3:
  jump ^bb1

^bb4:
  %3 = load %c.addr : (i16) -> i16
  %4 = cmp.slt %3, 0 : (i16, i16) -> i16
  brif %4, ^bb5, ^bb6

^bb5:
  jump ^bb7

^bb6:
  %5 = load %c.addr : (i16) -> i16
  %6 = sub %5, 1 : (i16, i16) -> i16
  store %6, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb7:
  %7 = load %c.addr : (i16) -> i16
  ret %7
}
)");

  // A 'continue' in the body jumps to the increment block, which jumps to the header. The entry block holds the
  // declaration of i.
  CHECK(function_text(module, 3) == R"(define @s(%n: i16) -> i16 {
^bb0:
  %n.addr = alloc 2 {align = 2} : (i16) -> i16
  %t = alloc 2 {align = 2} : (i16) -> i16
  %i = alloc 2 {align = 2} : (i16) -> i16
  store %n, %n.addr : (i16, i16) -> ()
  store 0, %t : (i16, i16) -> ()
  store 0, %i : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %i : (i16) -> i16
  %1 = load %n.addr : (i16) -> i16
  %2 = cmp.slt %0, %1 : (i16, i16) -> i16
  brif %2, ^bb2, ^bb6

^bb2:
  %3 = load %i : (i16) -> i16
  %4 = cmp.sgt %3, 2 : (i16, i16) -> i16
  brif %4, ^bb3, ^bb4

^bb3:
  jump ^bb5

^bb4:
  %5 = load %t : (i16) -> i16
  %6 = load %i : (i16) -> i16
  %7 = add %5, %6 : (i16, i16) -> i16
  store %7, %t : (i16, i16) -> ()
  jump ^bb5

^bb5:
  %8 = load %i : (i16) -> i16
  %9 = add %8, 1 : (i16, i16) -> i16
  store %9, %i : (i16, i16) -> ()
  jump ^bb1

^bb6:
  %10 = load %t : (i16) -> i16
  ret %10
}
)");

  // A 'continue' in a 'do' jumps to the condition block.
  CHECK(function_text(module, 5) == R"(define @d(%c: i16) -> i16 {
^bb0:
  %c.addr = alloc 2 {align = 2} : (i16) -> i16
  store %c, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %c.addr : (i16) -> i16
  %1 = cmp.sgt %0, 2 : (i16, i16) -> i16
  brif %1, ^bb2, ^bb3

^bb2:
  jump ^bb4

^bb3:
  %2 = load %c.addr : (i16) -> i16
  %3 = sub %2, 1 : (i16, i16) -> i16
  store %3, %c.addr : (i16, i16) -> ()
  jump ^bb4

^bb4:
  %4 = load %c.addr : (i16) -> i16
  brif %4, ^bb1, ^bb5

^bb5:
  %5 = load %c.addr : (i16) -> i16
  ret %5
}
)");

  // Each label names its block. The goto to done jumps forward, and the goto to top jumps back to form a loop.
  CHECK(function_text(module, 6) == R"(define @l(%n: i16) -> i16 {
^bb0:
  %n.addr = alloc 2 {align = 2} : (i16) -> i16
  %s = alloc 2 {align = 2} : (i16) -> i16
  store %n, %n.addr : (i16, i16) -> ()
  store 0, %s : (i16, i16) -> ()
  jump ^top

^top:
  %0 = load %n.addr : (i16) -> i16
  %1 = cmp.sle %0, 0 : (i16, i16) -> i16
  brif %1, ^bb1, ^bb2

^bb1:
  jump ^done

^bb2:
  %2 = load %n.addr : (i16) -> i16
  %3 = load %s : (i16) -> i16
  %4 = add %3, %2 : (i16, i16) -> i16
  store %4, %s : (i16, i16) -> ()
  %5 = load %n.addr : (i16) -> i16
  %6 = sub %5, 1 : (i16, i16) -> i16
  store %6, %n.addr : (i16, i16) -> ()
  jump ^top

^done:
  %7 = load %s : (i16) -> i16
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
