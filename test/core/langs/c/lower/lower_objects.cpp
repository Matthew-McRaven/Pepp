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
#include "core/compile/ssa/transforms/build_ssa.hpp"
#include "core/compile/ssa/transforms/promote.hpp"
#include "core/compile/ssa/verifier.hpp"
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
  constexpr std::string_view pep10_f = R"(define @f(%0: i16, %1: s8) -> i16 {
^bb0:
  %2 = alloc 2 {align = 2} : (i16) -> i16
  %3 = alloc 1 {align = 1} : (i16) -> i16
  %4 = alloc 2 {align = 2} : (i16) -> i16
  %5 = alloc 2 {align = 2} : (i16) -> i16
  store %0, %2 : (i16, i16) -> ()
  store.i8 %1, %3 : (i16, i16) -> ()
  store undef, %4 : (i16, i16) -> ()
  %6 = load %2 : (i16) -> i16
  %7 = load.s8 %3 : (i16) -> i16
  %8 = add %6, %7 : (i16, i16) -> i16
  store %8, %5 : (i16, i16) -> ()
  %9 = load %4 : (i16) -> i16
  %10 = load %5 : (i16) -> i16
  %11 = add %9, %10 : (i16, i16) -> i16
  ret %11
}
)";
  constexpr std::string_view rv32_f = R"(define @f(%0: i32, %1: u8) -> i32 {
^bb0:
  %2 = alloc 4 {align = 4} : (i32) -> i32
  %3 = alloc 1 {align = 1} : (i32) -> i32
  %4 = alloc 4 {align = 4} : (i32) -> i32
  %5 = alloc 4 {align = 4} : (i32) -> i32
  store %0, %2 : (i32, i32) -> ()
  store.i8 %1, %3 : (i32, i32) -> ()
  store undef, %4 : (i32, i32) -> ()
  %6 = load %2 : (i32) -> i32
  %7 = load.u8 %3 : (i32) -> i32
  %8 = add %6, %7 : (i32, i32) -> i32
  store %8, %5 : (i32, i32) -> ()
  %9 = load %4 : (i32) -> i32
  %10 = load %5 : (i32) -> i32
  %11 = add %9, %10 : (i32, i32) -> i32
  ret %11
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
    CHECK(function_text(module, 2) == fmt::format(R"(define @h(%0: {0}) -> {0} {{
^bb0:
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %2 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %3 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %1 : ({0}, {0}) -> ()
  store undef, %2 : ({0}, {0}) -> ()
  store undef, %3 : ({0}, {0}) -> ()
  %4 = load %1 : ({0}) -> {0}
  store %4, %3 : ({0}, {0}) -> ()
  store %4, %2 : ({0}, {0}) -> ()
  %5 = load %2 : ({0}) -> {0}
  ret %5
}}
)",
                                                  int_class, bytes));

    // A statement after a return goes in an unreachable block. main ends that block with ret 0. A function whose } is
    // reachable (m) ends with ret undef.
    CHECK(function_text(module, 3) == fmt::format(R"(define @main() -> {0} {{
^bb0:
  %0 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store undef, %0 : ({0}, {0}) -> ()
  ret 1

^bb1:
  store 2, %0 : ({0}, {0}) -> ()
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
    CHECK(ssa::promote(g, module).empty());
    ssa::build_ssa(g);
    CHECK(ssa::verify(g, module).empty());
    CHECK(ssa::verify_ssa(g, module).empty());
    CHECK(function_text(module, 1) == fmt::format(R"(define @g() -> {0} {{
^bb0:
  nop : () -> ()
  %0 = copy undef : ({0}) -> {0}
  %1 = copy %0 : ({0}) -> {0}
  ret %1
}}
)",
                                                  int_class));
  }
}
