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

TEST_CASE("C lowering reaches a member at its offset in the record",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CompileContext ctx(layout);
    ssa::Module module;
    lower_source(ctx,
                 "struct S { char c; int i; }; union U { int i; char c; };\n"
                 "int get(struct S *p) { return p->i; }\n"
                 "void set(void) { struct S s; s.i = 3; }\n"
                 "int first(union U *u) { return u->c; }\n"
                 "void copy(struct S *p) { struct S a; a = *p; struct S c = a; }\n",
                 module);
    REQUIRE(module.functions.size() == 4);
    for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
    // The char pads to the alignment of int, so i sits one int from the start.
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 int_bits = 8 * int_size;
    CHECK(function_text(module, 0).contains(fmt::format("add %0, {} :", int_size)));
    // The slot spans the whole record, since the char is padded to the alignment of int.
    CHECK(function_text(module, 1) == fmt::format(R"(define @set() {{
^bb0:
  %s = alloc {1} {{align = {0}}} : (i{2}) -> i{2}
  %0 = add %s, {0} : (i{2}, i{2}) -> i{2}
  store 3, %0 : (i{2}, i{2}) -> ()
  ret
}}
)",
                                                  int_size, 2 * int_size, int_bits));
    // A union member is at offset zero, so the access adds nothing.
    CHECK_FALSE(function_text(module, 2).contains(" = add "));
    // The assignment copies the record loaded through the parameter into the first local. The initializer copies that
    // local into the second.
    const std::string copy = function_text(module, 3);
    const auto blit = [&](std::string_view source, std::string_view destination) {
      return fmt::format("blit {0}, %{1} {{size = {2}}} : (i{3}, i{3}) -> ()", source, destination, 2 * int_size,
                         int_bits);
    };
    CHECK(copy.contains(blit("%0", "a")));
    CHECK(copy.contains(blit("%a", "c")));
  }
}
