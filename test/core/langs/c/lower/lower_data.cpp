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
#include "core/compile/ir_ssa/verifier.hpp"
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering defines file-scope objects as data",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int a[] = {1, 2}; int *p = a + 1; struct { char c; int i; } s = {1, 2}; int t;\n"
                 "static const int k = 3; union { int i; char c; } u = {7};\n",
                 module);
    for (const auto &data : module.data) CHECK(ssa::verify(data, module).empty());
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const unsigned bits = 8 * int_size;
    const std::string text = module_text(module);
    // p is a's address plus one element, s has padding before i, and t has no initializer.
    CHECK(text.contains(fmt::format("@a = global <{{ i{0} 1, i{0} 2 }}> {{align = {1}}}\n", bits, int_size)));
    CHECK(text.contains(fmt::format("@p = global <{{ i{0} @a+{1} }}> {{align = {1}}}\n", bits, int_size)));
    CHECK(text.contains(fmt::format("@s = global <{{ i8 1, [{2} x i8] zeroinitializer, i{0} 2 }}> {{align = {1}}}\n",
                                    bits, int_size, int_size - 1)));
    CHECK(text.contains(fmt::format("@t = global <{{ [{0} x i8] zeroinitializer }}> {{align = {0}}}\n", int_size)));
    CHECK(text.contains(fmt::format("@u = global <{{ i{0} 7 }}> {{align = {1}}}\n", bits, int_size)));
    CHECK(text.contains(fmt::format("@k = internal constant <{{ i{0} 3 }}> {{align = {1}}}\n", bits, int_size)));
  }
}

TEST_CASE("C lowering shares one data object between equal string literals",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "const char *greet(void) { return \"hi\\0yo\"; }\n"
                 "char *s = \"hi\\0yo\";\n"
                 "const unsigned short *wide(void) { return u\"ab\"; }\n",
                 module);
    for (const auto &data : module.data) CHECK(ssa::verify(data, module).empty());
    const u64 pointer_size = layout.ptr_t.size;
    const unsigned bits = 8 * pointer_size;
    const std::string text = module_text(module);
    CHECK(function_text(module, 0) == fmt::format("define @greet() -> i{}", bits) + " {\n^bb0:\n  ret @.str\n}\n");
    // The embedded zero stays, and s shares the string object of greet.
    CHECK(text.contains("@.str = internal constant <{ [6 x i8] c\"hi\\x00yo\\x00\" }>\n"));
    CHECK(text.contains(fmt::format("@s = global <{{ i{0} @.str }}> {{align = {1}}}\n", bits, pointer_size)));
    // A char16_t unit takes two bytes in the target's byte order.
    const bool big = layout.byte_order == bits::Order::BigEndian;
    const std::string units = big ? "\\x00a\\x00b\\x00\\x00" : "a\\x00b\\x00\\x00\\x00";
    CHECK(text.contains(fmt::format("@.str.1 = internal constant <{{ [6 x i8] c\"{}\" }}> {{align = 2}}\n", units)));
    CHECK_FALSE(text.contains("@.str.2"));
  }
}

TEST_CASE("C lowering defines each static local as a data object of its function",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "int a(void) { static int n = 1; return ++n; }\n"
                 "int b(void) { static int n; static int *p = &n; { static int n = 2; } return *p; }\n"
                 "int c(void) { extern int g; return g; }\n",
                 module);
    REQUIRE(module.functions.size() == 3);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    for (const auto &data : module.data) CHECK(ssa::verify(data, module).empty());
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 pointer_size = layout.ptr_t.size;
    const std::string text = module_text(module);
    CHECK(text.contains(fmt::format("@a.n = internal global <{{ i{} 1 }}> {{align = {}}}\n", 8 * int_size, int_size)));
    CHECK(text.contains(
        fmt::format("@b.n = internal global <{{ [{0} x i8] zeroinitializer }}> {{align = {0}}}\n", int_size)));
    CHECK(text.contains(fmt::format("@b.p = internal global <{{ i{} @b.n }}> {{align = {}}}\n", 8 * pointer_size,
                                    pointer_size)));
    // The inner n of b collides with the outer n.
    CHECK(text.contains(fmt::format("@b.n.1 = internal global <{{ i{} 2 }}>", 8 * int_size)));
    CHECK(function_text(module, 0).contains("load @a.n"));
    CHECK(function_text(module, 0).contains(", @a.n"));
    CHECK(function_text(module, 2).contains("load @g"));
  }
}

TEST_CASE("C lowering takes the linkage of a definition from its declarations",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "static int f(void); int f(void) { return 1; }\n"
                 "static int s; extern int s; int h(void) { return f() + s; }\n"
                 "inline int g(void); inline int g(void) { return 2; }\n"
                 "inline int k(void) { return 3; } extern int k(void);\n"
                 "static inline int m(void) { return 4; }\n"
                 "constexpr int c = 6; static constexpr int d = 7;\n",
                 module);
    REQUIRE(module.functions.size() == 5);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    // A later declaration, even the defining one, does not change internal linkage.
    CHECK(function_text(module, 0).contains("define internal @f("));
    CHECK(module_text(module).contains("@s = internal global"));
    CHECK(function_text(module, 1).contains("define @h("));
    CHECK(function_text(module, 2).contains("define available_externally @g("));
    // The 'extern' declaration after the definition of k makes the definition external.
    CHECK(function_text(module, 3).contains("define @k("));
    CHECK(function_text(module, 4).contains("define internal @m("));
    CHECK(module_text(module).contains("@c = internal constant"));
    CHECK(module_text(module).contains("@d = internal constant"));
  }
  // GNU C89 exports a plain inline definition.
  CompileOptions c89;
  c89.std = CStd::C89;
  CompileContext ctx(pep10_data_layout(), c89);
  ssa::Module module;
  lower_source(ctx, "inline int f(void) { return 1; }\n", module);
  CHECK(function_text(module, 0).contains("define @f("));
}
