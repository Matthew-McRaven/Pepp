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
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/build_ssa.hpp"
#include "core/compile/ir_ssa/transforms/promote.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering stores each object in a slot",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view int_class;
    // The expected text of f. Plain char is signed on pep10 and unsigned on rv32.
    std::string_view f;
  };
  constexpr std::string_view pep10_f = R"(define @f(%a: i16, %c: s8) -> i16 {
^bb0:
  %a.addr = alloc 2 {align = 2} : (i16) -> i16
  %c.addr = alloc 1 {align = 1} : (i16) -> i16
  %x = alloc 2 {align = 2} : (i16) -> i16
  %y = alloc 2 {align = 2} : (i16) -> i16
  store %a, %a.addr : (i16, i16) -> ()
  store.i8 %c, %c.addr : (i16, i16) -> ()
  store undef, %x : (i16, i16) -> ()
  %0 = load %a.addr : (i16) -> i16
  %1 = load.s8 %c.addr : (i16) -> i16
  %2 = add %0, %1 : (i16, i16) -> i16
  store %2, %y : (i16, i16) -> ()
  %3 = load %x : (i16) -> i16
  %4 = load %y : (i16) -> i16
  %5 = add %3, %4 : (i16, i16) -> i16
  ret %5
}
)";
  constexpr std::string_view rv32_f = R"(define @f(%a: i32, %c: u8) -> i32 {
^bb0:
  %a.addr = alloc 4 {align = 4} : (i32) -> i32
  %c.addr = alloc 1 {align = 1} : (i32) -> i32
  %x = alloc 4 {align = 4} : (i32) -> i32
  %y = alloc 4 {align = 4} : (i32) -> i32
  store %a, %a.addr : (i32, i32) -> ()
  store.i8 %c, %c.addr : (i32, i32) -> ()
  store undef, %x : (i32, i32) -> ()
  %0 = load %a.addr : (i32) -> i32
  %1 = load.u8 %c.addr : (i32) -> i32
  %2 = add %0, %1 : (i32, i32) -> i32
  store %2, %y : (i32, i32) -> ()
  %3 = load %x : (i32) -> i32
  %4 = load %y : (i32) -> i32
  %5 = add %3, %4 : (i32, i32) -> i32
  ret %5
}
)";
  for (const auto &[layout, int_class, f] :
       {Target{pep10(), "i16", pep10_f}, Target{rv32(), "i32", rv32_f}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int f(int a, char c) { int x; int y = a + c; return (x) + y; }\n"
                 "int g(void) { int x; return x; }\n"
                 "int h(int c) { int a; int b; a = b = c; return a; }\n"
                 "int main(void) { int x; return 1; x = 2; }\n"
                 "int m(void) { }\n",
                 module);
    REQUIRE(module.functions.size() == 5);
    CHECK(function_text(module, 0) == f);
    // a = b = c reads c once and stores it to b, then to a.
    const unsigned bytes = layout.int_t.size;
    CHECK(function_text(module, 2) == fmt::format(R"(define @h(%c: {0}) -> {0} {{
^bb0:
  %c.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %a = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %b = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %c, %c.addr : ({0}, {0}) -> ()
  store undef, %a : ({0}, {0}) -> ()
  store undef, %b : ({0}, {0}) -> ()
  %0 = load %c.addr : ({0}) -> {0}
  store %0, %b : ({0}, {0}) -> ()
  store %0, %a : ({0}, {0}) -> ()
  %1 = load %a : ({0}) -> {0}
  ret %1
}}
)",
                                                  int_class, bytes));

    // A statement after a return goes in an unreachable block. main ends that block with ret 0. A function whose } is
    // reachable (m) ends with ret undef.
    CHECK(function_text(module, 3) == fmt::format(R"(define @main() -> {0} {{
^bb0:
  %x = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store undef, %x : ({0}, {0}) -> ()
  ret 1

^bb1:
  store 2, %x : ({0}, {0}) -> ()
  ret 0
}}
)",
                                                  int_class, bytes));
    CHECK(function_text(module, 4) == fmt::format(R"(define @m() -> {0} {{
^bb0:
  ret undef
}}
)",
                                                  int_class));

    // g stores undef to its slot, so promote has a store to rewrite as a copy.
    ssa::Function &g = *module.functions[1];
    ssa::PassContext context(ctx.sources());
    CHECK(ssa::promote(g, module, context).empty());
    CHECK(ssa::build_ssa(g, module, context).empty());
    CHECK(ssa::verify(g, module).empty());
    CHECK(ssa::verify_ssa(g, module).empty());
    CHECK(function_text(module, 1) == fmt::format(R"(define @g() -> {0} {{
^bb0:
  nop : () -> ()
  %x = copy undef : ({0}) -> {0}
  %0 = copy %x : ({0}) -> {0}
  ret %0
}}
)",
                                                  int_class));
  }
}

TEST_CASE("C lowering accesses a file-scope object by its symbol",
          "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  CompileContext ctx(pep10());
  ssa::Module module;
  lower_source(ctx,
               "extern int g; extern volatile int out;\n"
               "int get(void) { return g; }\n"
               "void set(int v) { g = v; out = v; }\n"
               "int *addr(void) { return &g; }\n"
               "int ga[3]; int sum(void) { int la[2]; la[1] = 5; return la[1] + ga[2]; }\n"
               "int (*whole(void))[3] { return &ga; }\n",
               module);
  REQUIRE(module.functions.size() == 5);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  CHECK(function_text(module, 0) == R"(define @get() -> i16 {
^bb0:
  %0 = load @g : (i16) -> i16
  ret %0
}
)");
  // Only the store to out carries {volatile}.
  CHECK(function_text(module, 1) == R"(define @set(%v: i16) {
^bb0:
  %v.addr = alloc 2 {align = 2} : (i16) -> i16
  store %v, %v.addr : (i16, i16) -> ()
  %0 = load %v.addr : (i16) -> i16
  store %0, @g : (i16, i16) -> ()
  %1 = load %v.addr : (i16) -> i16
  store %1, @out {volatile} : (i16, i16) -> ()
  ret
}
)");
  CHECK(function_text(module, 2) == R"(define @addr() -> i16 {
^bb0:
  ret @g
}
)");
  // Decay yields the slot or symbol with no load, and '&ga' yields the same address.
  CHECK(function_text(module, 3) == R"(define @sum() -> i16 {
^bb0:
  %la = alloc 4 {align = 2} : (i16) -> i16
  %0 = add %la, 2 : (i16, i16) -> i16
  store 5, %0 : (i16, i16) -> ()
  %1 = add %la, 2 : (i16, i16) -> i16
  %2 = load %1 : (i16) -> i16
  %3 = add @ga, 4 : (i16, i16) -> i16
  %4 = load %3 : (i16) -> i16
  %5 = add %2, %4 : (i16, i16) -> i16
  ret %5
}
)");
  CHECK(function_text(module, 4) == R"(define @whole() -> i16 {
^bb0:
  ret @ga
}
)");
}
