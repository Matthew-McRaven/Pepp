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
#include "core/compile/ir_tac/verifier.hpp"
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering copies the constant image of an initializer",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    ctx.vfs().add_file("/r.bin", "\x01\xFF");
    tac::Module module;
    lower_source(ctx,
                 "long e[] = {5,\n#embed \"/r.bin\"\n};\n"
                 "int *q = (int[]){1, 2};\n"
                 "int f(int v) { int a[4] = {[2] = 1, [3] = v}; return a[3]; }\n"
                 "int *g(void) { int *p = (int[]){7, 8}; return p; }\n"
                 "char h(void) { char s[4] = \"hi\"; return s[1]; }\n",
                 module);
    REQUIRE(module.functions.size() == 3);
    for (const auto &fn : module.functions) CHECK(tac::verify_ssa(*fn, module).empty());
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 int_bits = 8 * int_size;
    const std::string text = module_text(module);
    CHECK(text.contains("@e = global <{ i32 5, i32 1, i32 255 }>"));
    CHECK(text.contains(fmt::format("@.compoundliteral = internal global <{{ i{0} 1, i{0} 2 }}>", int_bits)));
    CHECK(text.contains(fmt::format("@q = global <{{ i{} @.compoundliteral }}>", tac::pointer_type(layout).bits)));
    // The image holds zeros for a non-constant element, and a store after the blit fills it.
    CHECK(text.contains(
        fmt::format("@.const = internal constant <{{ [{} x i8] zeroinitializer, i{} 1, [{} x i8] zeroinitializer }}>",
                    2 * int_size, int_bits, int_size)));
    const std::string f = function_text(module, 0);
    CHECK(f.contains(
        fmt::format("blit @.const, %a {{size = {}, align = {}}}", 4 * int_size, layout.int_spec(IntKind::Int).align)));
    CHECK(f.contains(fmt::format("add %a, {} :", 3 * int_size)));
    // A local compound literal is a slot initialized from its image.
    CHECK(text.contains(fmt::format("@.const.1 = internal constant <{{ i{0} 7, i{0} 8 }}>", int_bits)));
    const std::string g = function_text(module, 1);
    CHECK(g.contains("blit @.const.1, %compoundliteral"));
    CHECK(g.contains("store %compoundliteral, %p"));
    CHECK(text.contains("@.const.2 = internal constant <{ [3 x i8] c\"hi\\x00\", [1 x i8] zeroinitializer }>"));
    CHECK(function_text(module, 2).contains("blit @.const.2, %s"));
  }
}

TEST_CASE("C lowering exports a plain inline definition in GNU C89",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileOptions c89;
  c89.std = LangStandard::C89;
  CompileContext ctx(pep10_data_layout(), c89);
  tac::Module module;
  lower_source(ctx, "inline int f(void) { return 1; }\n", module);
  CHECK(function_text(module, 0).contains("define @f("));
}
