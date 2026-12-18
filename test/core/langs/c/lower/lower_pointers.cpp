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
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering converts, compares, addresses and dereferences pointers",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view pointer_class;
    // The instructions after the load in l. Only pep10 extends the pointer, since its long is wider.
    std::string_view long_tail;
  };
  const std::string_view pep10_tail = "  %3 = ext.u16 %2 : (i16) -> i32\n  ret %3";
  for (const auto &[layout, pointer_class, long_tail] :
       {Target{pep10(), "i16", pep10_tail}, Target{rv32(), "i32", "  ret %2"}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int *z(void) { return 0; }\n"
                 "long l(int *p) { return (long)p; }\n"
                 "int c(int *p, int *q) { return p ? p < q : !q; }\n"
                 "int r(int *p) { *p = *p + 1; return *p; }\n"
                 "int e(void) { int x = 1; int *p = &x; *p = 2; return x; }\n"
                 "int *n(void) { return nullptr; }\n"
                 "int *a(int *p) { return &*p; }\n",
                 module);
    REQUIRE(module.functions.size() == 7);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    // A null pointer constant needs no conversion instruction.
    CHECK(function_text(module, 0) == fmt::format("define @z() -> {0} {{\n^bb0:\n  ret 0\n}}\n", pointer_class));
    // Converting a pointer to a long zero-extends.
    const unsigned bytes = layout.ptr_t.size;
    CHECK(function_text(module, 1) == fmt::format(R"(define @l(%0: {0}) -> i32 {{
^bb0:
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %1 : ({0}, {0}) -> ()
  %2 = load %1 : ({0}) -> {0}
{2}
}}
)",
                                                  pointer_class, bytes, long_tail));
    // Pointers compare as unsigned values, and a pointer branches like an integer.
    CHECK(function_text(module, 2) == fmt::format(R"(define @c(%0: {0}, %1: {0}) -> {0} {{
^bb0:
  %2 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %3 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %2 : ({0}, {0}) -> ()
  store %1, %3 : ({0}, {0}) -> ()
  %4 = load %2 : ({0}) -> {0}
  brif %4, ^bb1, ^bb2

^bb1:
  %5 = load %2 : ({0}) -> {0}
  %6 = load %3 : ({0}) -> {0}
  %7 = cmp.ult %5, %6 : ({0}, {0}) -> {0}
  jump ^bb3(%7)

^bb2:
  %8 = load %3 : ({0}) -> {0}
  %9 = cmp.eq %8, 0 : ({0}, {0}) -> {0}
  jump ^bb3(%9)

^bb3(%10: {0}):
  ret %10
}}
)",
                                                  pointer_class, bytes));
    // Each *p reloads p from its slot, then accesses memory through that value.
    CHECK(function_text(module, 3) == fmt::format(R"(define @r(%0: {0}) -> {0} {{
^bb0:
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %1 : ({0}, {0}) -> ()
  %2 = load %1 : ({0}) -> {0}
  %3 = load %2 : ({0}) -> {0}
  %4 = add %3, 1 : ({0}, {0}) -> {0}
  %5 = load %1 : ({0}) -> {0}
  store %4, %5 : ({0}, {0}) -> ()
  %6 = load %1 : ({0}) -> {0}
  %7 = load %6 : ({0}) -> {0}
  ret %7
}}
)",
                                                  pointer_class, bytes));
    // &x stores the address of x in p. The pointer is stored, so p's alloc is the one promote removes. nullptr needs no
    // conversion, and &*p yields p without a load through it.
    CHECK(function_text(module, 4) == fmt::format(R"(define @e() -> {0} {{
^bb0:
  %0 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store 1, %0 : ({0}, {0}) -> ()
  store %0, %1 : ({0}, {0}) -> ()
  %2 = load %1 : ({0}) -> {0}
  store 2, %2 : ({0}, {0}) -> ()
  %3 = load %0 : ({0}) -> {0}
  ret %3
}}
)",
                                                  pointer_class, bytes));
    CHECK(function_text(module, 5) == fmt::format("define @n() -> {0} {{\n^bb0:\n  ret 0\n}}\n", pointer_class));
    CHECK(function_text(module, 6) == fmt::format(R"(define @a(%0: {0}) -> {0} {{
^bb0:
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %1 : ({0}, {0}) -> ()
  %2 = load %1 : ({0}) -> {0}
  ret %2
}}
)",
                                                  pointer_class, bytes));
    // x's address is stored, so promote keeps x's alloc and turns p's alloc into a Nop.
    ssa::Function &e = *module.functions[4];
    CHECK(ssa::promote(e, module).empty());
    ssa::build_ssa(e);
    CHECK(ssa::verify_ssa(e, module).empty());
    CHECK(e.start()->ins[0].op.op == ssa::Op::Alloc);
    CHECK(e.start()->ins[1].op.op == ssa::Op::Nop);
  }
}

TEST_CASE("C lowering adds to and subtracts pointers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  struct Target {
    DataLayout layout;
    std::string_view pointer_class;
    // The instructions after the division in d. Only pep10 extends the result, since its long is wider.
    std::string_view difference_tail;
  };
  const std::string_view pep10_tail = "  %8 = ext.s16 %7 : (i16) -> i32\n  ret %8";
  for (const auto &[layout, pointer_class, difference_tail] :
       {Target{pep10(), "i16", pep10_tail}, Target{rv32(), "i32", "  ret %7"}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int g(int *p, int i) { return p[i]; }\n"
                 "long d(int *p, int *q) { return p - q; }\n"
                 "int *s(int *p) { p += 2; return p++ + 1; }\n",
                 module);
    REQUIRE(module.functions.size() == 3);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    const unsigned bytes = layout.ptr_t.size;
    const unsigned int_bytes = layout.int_t.size;
    // p[i] is *(p + i), so lowering multiplies the index by the size of int.
    CHECK(function_text(module, 0) == fmt::format(R"(define @g(%0: {0}, %1: {0}) -> {0} {{
^bb0:
  %2 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %3 = alloc {2} {{align = {2}}} : ({0}) -> {0}
  store %0, %2 : ({0}, {0}) -> ()
  store %1, %3 : ({0}, {0}) -> ()
  %4 = load %2 : ({0}) -> {0}
  %5 = load %3 : ({0}) -> {0}
  %6 = mul %5, {2} : ({0}, {0}) -> {0}
  %7 = add %4, %6 : ({0}, {0}) -> {0}
  %8 = load %7 : ({0}) -> {0}
  ret %8
}}
)",
                                                  pointer_class, bytes, int_bytes));
    // A pointer difference divides the byte difference by the element size.
    CHECK(function_text(module, 1) == fmt::format(R"(define @d(%0: {0}, %1: {0}) -> i32 {{
^bb0:
  %2 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %3 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %2 : ({0}, {0}) -> ()
  store %1, %3 : ({0}, {0}) -> ()
  %4 = load %2 : ({0}) -> {0}
  %5 = load %3 : ({0}) -> {0}
  %6 = sub %4, %5 : ({0}, {0}) -> {0}
  %7 = div %6, {2} : ({0}, {0}) -> {0}
{3}
}}
)",
                                                  pointer_class, bytes, int_bytes, difference_tail));
    // A constant index folds into the element size, so p += 2 adds twice the size of int and p++ adds the size of int.
    CHECK(function_text(module, 2) == fmt::format(R"(define @s(%0: {0}) -> {0} {{
^bb0:
  %1 = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %0, %1 : ({0}, {0}) -> ()
  %2 = load %1 : ({0}) -> {0}
  %3 = add %2, {3} : ({0}, {0}) -> {0}
  store %3, %1 : ({0}, {0}) -> ()
  %4 = load %1 : ({0}) -> {0}
  %5 = add %4, {2} : ({0}, {0}) -> {0}
  store %5, %1 : ({0}, {0}) -> ()
  %6 = add %4, {2} : ({0}, {0}) -> {0}
  ret %6
}}
)",
                                                  pointer_class, bytes, int_bytes, 2 * int_bytes));
  }
}
