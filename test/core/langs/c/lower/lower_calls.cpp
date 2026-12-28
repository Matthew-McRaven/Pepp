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
#include "core/compile/ir_ssa/verifier.hpp"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering calls a function by name",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileContext ctx(pep10_data_layout());
  ssa::Module module;
  lower_source(ctx,
               "int f(int a, int b, int c);\n"
               "int g(void) { f(1, 2, 3); return f(4, 5, 6); }\n"
               "void v(int *p) { *p = 1; return; }\n"
               "int h(int x) { v(&x); return x; }\n"
               "int k(int x) { x += g(); return x; }\n"
               "void w(int *p) { *p = 2; }\n"
               "int apply(int (*fp)(int), int x) { return fp(x); }\n"
               "int twice(int x) { return x + x; }\n"
               "int m(void) { return apply(twice, 1) + apply(&twice, 2); }\n"
               "int b(void) { int e(int); return e(1); }\n"
               "int d(int (*fp)(int)) { return (*fp)(1) + (**fp)(2) + (*twice)(3); }\n",
               module);
  REQUIRE(module.functions.size() == 10);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // The first call's result is discarded, and f is declared but not defined.
  CHECK(function_text(module, 0) == R"(define @g() -> i16 {
^bb0:
  %0 = call @f(1, 2, 3) : (i16, i16, i16) -> i16
  %1 = call @f(4, 5, 6) : (i16, i16, i16) -> i16
  ret %1
}
)");
  // A void function has no result type. w falls off its end, which lower_function verifies ends in a ret with no value.
  CHECK(function_text(module, 1) == R"(define @v(%p: i16) {
^bb0:
  %p.addr = alloc 2 {align = 2} : (i16) -> i16
  store %p, %p.addr : (i16, i16) -> ()
  %0 = load %p.addr : (i16) -> i16
  store 1, %0 : (i16, i16) -> ()
  ret
}
)");
  // A void call has no result.
  CHECK(function_text(module, 2) == R"(define @h(%x: i16) -> i16 {
^bb0:
  %x.addr = alloc 2 {align = 2} : (i16) -> i16
  store %x, %x.addr : (i16, i16) -> ()
  call @v(%x.addr) : (i16) -> ()
  %0 = load %x.addr : (i16) -> i16
  ret %0
}
)");
  // The call comes first, since the operands of += are unsequenced, and the target is loaded and stored once.
  CHECK(function_text(module, 3) == R"(define @k(%x: i16) -> i16 {
^bb0:
  %x.addr = alloc 2 {align = 2} : (i16) -> i16
  store %x, %x.addr : (i16, i16) -> ()
  %0 = call @g() : () -> i16
  %1 = load %x.addr : (i16) -> i16
  %2 = add %1, %0 : (i16, i16) -> i16
  store %2, %x.addr : (i16, i16) -> ()
  %3 = load %x.addr : (i16) -> i16
  ret %3
}
)");
  // The callee is lowered before the arguments. Both twice and &twice give the address of twice.
  CHECK(function_text(module, 5) == R"(define @apply(%fp: i16, %x: i16) -> i16 {
^bb0:
  %fp.addr = alloc 2 {align = 2} : (i16) -> i16
  %x.addr = alloc 2 {align = 2} : (i16) -> i16
  store %fp, %fp.addr : (i16, i16) -> ()
  store %x, %x.addr : (i16, i16) -> ()
  %0 = load %fp.addr : (i16) -> i16
  %1 = load %x.addr : (i16) -> i16
  %2 = call %0(%1) : (i16) -> i16
  ret %2
}
)");
  CHECK(function_text(module, 7) == R"(define @m() -> i16 {
^bb0:
  %0 = call @apply(@twice, 1) : (i16, i16) -> i16
  %1 = call @apply(@twice, 2) : (i16, i16) -> i16
  %2 = add %0, %1 : (i16, i16) -> i16
  ret %2
}
)");
  // '*' yields a function designator, which decays back to the pointer (C23 6.3.2.1p4), so it adds no load.
  CHECK(function_text(module, 9) == R"(define @d(%fp: i16) -> i16 {
^bb0:
  %fp.addr = alloc 2 {align = 2} : (i16) -> i16
  store %fp, %fp.addr : (i16, i16) -> ()
  %0 = load %fp.addr : (i16) -> i16
  %1 = call %0(1) : (i16) -> i16
  %2 = load %fp.addr : (i16) -> i16
  %3 = call %2(2) : (i16) -> i16
  %4 = add %1, %3 : (i16, i16) -> i16
  %5 = call @twice(3) : (i16) -> i16
  %6 = add %4, %5 : (i16, i16) -> i16
  ret %6
}
)");
  // Lowering declares each used function that no function defines, in order of first use (e is declared in a block).
  REQUIRE(module.declarations.size() == 2);
  CHECK(module_text(module).contains("declare @f(i16, i16, i16) -> i16\ndeclare @e(i16) -> i16\n"));
}
