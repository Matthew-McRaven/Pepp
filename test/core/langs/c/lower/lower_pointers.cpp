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
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/build_ssa.hpp"
#include "core/compile/ir_ssa/transforms/promote.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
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
  const std::string_view pep10_tail = "  %1 = ext.u16 %0 : (i16) -> i32\n  ret %1";
  for (const auto &[layout, pointer_class, long_tail] :
       {Target{pep10(), "i16", pep10_tail}, Target{rv32(), "i32", "  ret %0"}}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int *z(void) { return 0; }\n"
                 "long l(int *p) { return (long)p; }\n"
                 "int c(int *p, int *q) { return p ? p < q : !q; }\n"
                 "int r(int *p) { *p = *p + 1; return *p; }\n"
                 "int e(void) { int x = 1; int *p = &x; *p = 2; return x; }\n"
                 "int *n(void) { return nullptr; }\n"
                 "int *a(int *p) { return &*p; }\n"
                 "void out(volatile int *p) { *p = 1; *p = 1; }\n",
                 module);
    REQUIRE(module.functions.size() == 8);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    // A null pointer constant needs no conversion instruction.
    CHECK(function_text(module, 0) == fmt::format("define @z() -> {0} {{\n^bb0:\n  ret 0\n}}\n", pointer_class));
    // Converting a pointer to a long zero-extends.
    const unsigned bytes = layout.ptr_t.size;
    CHECK(function_text(module, 1) == fmt::format(R"(define @l(%p: {0}) -> i32 {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
{2}
}}
)",
                                                  pointer_class, bytes, long_tail));
    // Pointers compare as unsigned values, and a pointer branches like an integer.
    CHECK(function_text(module, 2) == fmt::format(R"(define @c(%p: {0}, %q: {0}) -> {0} {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %q.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  store %q, %q.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  brif %0, ^bb1, ^bb2

^bb1:
  %1 = load %p.addr : ({0}) -> {0}
  %2 = load %q.addr : ({0}) -> {0}
  %3 = cmp.ult %1, %2 : ({0}, {0}) -> {0}
  jump ^bb3(%3)

^bb2:
  %4 = load %q.addr : ({0}) -> {0}
  %5 = cmp.eq %4, 0 : ({0}, {0}) -> {0}
  jump ^bb3(%5)

^bb3(%6: {0}):
  ret %6
}}
)",
                                                  pointer_class, bytes));
    // Each *p reloads p from its slot, then accesses memory through that value.
    CHECK(function_text(module, 3) == fmt::format(R"(define @r(%p: {0}) -> {0} {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  %1 = load %0 : ({0}) -> {0}
  %2 = add %1, 1 : ({0}, {0}) -> {0}
  %3 = load %p.addr : ({0}) -> {0}
  store %2, %3 : ({0}, {0}) -> ()
  %4 = load %p.addr : ({0}) -> {0}
  %5 = load %4 : ({0}) -> {0}
  ret %5
}}
)",
                                                  pointer_class, bytes));
    // &x stores the address of x in p. The pointer is stored, so p's alloc is the one promote removes. nullptr needs no
    // conversion, and &*p yields p without a load through it.
    CHECK(function_text(module, 4) == fmt::format(R"(define @e() -> {0} {{
^bb0:
  %x = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %p = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store 1, %x : ({0}, {0}) -> ()
  store %x, %p : ({0}, {0}) -> ()
  %0 = load %p : ({0}) -> {0}
  store 2, %0 : ({0}, {0}) -> ()
  %1 = load %x : ({0}) -> {0}
  ret %1
}}
)",
                                                  pointer_class, bytes));
    CHECK(function_text(module, 5) == fmt::format("define @n() -> {0} {{\n^bb0:\n  ret 0\n}}\n", pointer_class));
    CHECK(function_text(module, 6) == fmt::format(R"(define @a(%p: {0}) -> {0} {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  ret %0
}}
)",
                                                  pointer_class, bytes));
    // A store through a pointer to volatile is volatile, but the load of p is not.
    CHECK(function_text(module, 7) == fmt::format(R"(define @out(%p: {0}) {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  store 1, %0 {{volatile}} : ({0}, {0}) -> ()
  %1 = load %p.addr : ({0}) -> {0}
  store 1, %1 {{volatile}} : ({0}, {0}) -> ()
  ret
}}
)",
                                                  pointer_class, bytes));
    // x's address is stored, so promote keeps x's alloc and turns p's alloc into a Nop.
    ssa::Function &e = *module.functions[4];
    ssa::PassContext context(ctx.sources());
    CHECK(ssa::promote(e, module, context).empty());
    CHECK(ssa::build_ssa(e, module, context).empty());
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
  const std::string_view pep10_tail = "  %4 = ext.s16 %3 : (i16) -> i32\n  ret %4";
  for (const auto &[layout, pointer_class, difference_tail] :
       {Target{pep10(), "i16", pep10_tail}, Target{rv32(), "i32", "  ret %3"}}) {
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
    CHECK(function_text(module, 0) == fmt::format(R"(define @g(%p: {0}, %i: {0}) -> {0} {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %i.addr = alloc {2} {{align = {2}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  store %i, %i.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  %1 = load %i.addr : ({0}) -> {0}
  %2 = mul %1, {2} : ({0}, {0}) -> {0}
  %3 = add %0, %2 : ({0}, {0}) -> {0}
  %4 = load %3 : ({0}) -> {0}
  ret %4
}}
)",
                                                  pointer_class, bytes, int_bytes));
    // A pointer difference divides the byte difference by the element size.
    CHECK(function_text(module, 1) == fmt::format(R"(define @d(%p: {0}, %q: {0}) -> i32 {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  %q.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  store %q, %q.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  %1 = load %q.addr : ({0}) -> {0}
  %2 = sub %0, %1 : ({0}, {0}) -> {0}
  %3 = div %2, {2} : ({0}, {0}) -> {0}
{3}
}}
)",
                                                  pointer_class, bytes, int_bytes, difference_tail));
    // A constant index folds into the element size, so p += 2 adds twice the size of int and p++ adds the size of int.
    CHECK(function_text(module, 2) == fmt::format(R"(define @s(%p: {0}) -> {0} {{
^bb0:
  %p.addr = alloc {1} {{align = {1}}} : ({0}) -> {0}
  store %p, %p.addr : ({0}, {0}) -> ()
  %0 = load %p.addr : ({0}) -> {0}
  %1 = add %0, {3} : ({0}, {0}) -> {0}
  store %1, %p.addr : ({0}, {0}) -> ()
  %2 = load %p.addr : ({0}) -> {0}
  %3 = add %2, {2} : ({0}, {0}) -> {0}
  store %3, %p.addr : ({0}, {0}) -> ()
  %4 = add %2, {2} : ({0}, {0}) -> {0}
  ret %4
}}
)",
                                                  pointer_class, bytes, int_bytes, 2 * int_bytes));
  }
}
