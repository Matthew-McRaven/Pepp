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
#include "core/compile/ssa/verifier.hpp"
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering defines file-scope objects as data", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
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
