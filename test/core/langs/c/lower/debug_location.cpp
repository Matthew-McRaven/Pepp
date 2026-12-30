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

#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering records source locations",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileContext ctx(pep10_data_layout());
  tac::Module module;
  lower_to_tac(ctx,
               parse_source(ctx, "#define TWICE(x) ((x) * 2)\n"
                                 "int f(int n) {\n"
                                 "  int y = n;\n"
                                 "  y = TWICE(y)\n"
                                 "      + 1;\n"
                                 "#line 40 \"renamed.c\"\n"
                                 "  return y;\n"
                                 "}\n"
                                 "void g(int n) {\n"
                                 "  _Alignas(16) int a;\n"
                                 "}\n"),
               module);
  const std::string f = tac::to_string(*module.functions[0], module, ctx.sources());
  CAPTURE(f);
  CHECK(f.contains(R"(%n.addr = alloc 2 {align = 2, loc = ["main.c", 2, 11]})"));
  CHECK(f.contains(R"(%y = alloc 2 {align = 2, loc = ["main.c", 3, 7]})"));
  // The multiplication takes the location of TWICE, and #line sets the file and line of the last load.
  CHECK(f.contains(R"(= mul %1, 2 {loc = ["main.c", 4, 7]})"));
  CHECK(f.contains(R"(= add %2, 1 {loc = ["main.c", 5, 7]})"));
  CHECK(f.contains(R"(store %3, %y {loc = ["main.c", 4, 5]})"));
  CHECK(f.contains(R"(= load %y {loc = ["renamed.c", 40, 10]})"));
  CHECK(f.contains(R"(ret %4 {loc = ["renamed.c", 40, 3]})"));
  // The implicit return of g takes the location of its closing brace.
  const std::string g = tac::to_string(*module.functions[1], module, ctx.sources());
  CAPTURE(g);
  CHECK(g.contains(R"(ret {loc = ["renamed.c", 44, 1]})"));
  // Rounding the address of an over-aligned object takes the prologue's location, here that of the parameter.
  CHECK(g.contains(R"(= add %a, 15 {loc = ["renamed.c", 42, 12]})"));
}
