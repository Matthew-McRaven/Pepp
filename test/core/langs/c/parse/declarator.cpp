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
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/layout.hpp"
#include "fmt/format.h"

using namespace c_parser_test;

TEST_CASE("C parser diagnoses invalid derived types",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int f[n]; void v[2]; int z[0]; int h[1.5];\n"
                                      "int w[2](void); int x()[3]; int (*restrict r)(void);\n"
                                      "typedef int F(void); const F k;\n"
                                      "char huge[4294967296];\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, to_string(UnknownIdentifier, "n"), IncompleteElement, InvalidArrayBound, NotConstant,
                 FunctionElement, InvalidReturnType, RestrictedObject, QualifiedFunction, ArrayTooLarge);

  // The terminating null puts the second and third literals over SIZE_MAX bytes.
  CompileContext pep10(pep10_data_layout());
  const u64 limit = size_max(pep10.layout());
  const auto literal_unit = parse_source(pep10, fmt::format("typeof(\"{}\") x; typeof(\"{}\") y; typeof(U\"{}\") z;",
                                                            std::string(limit - 1, 'a'), std::string(limit, 'a'),
                                                            std::string(limit / 4, 'a')));
  CHECK(literal_unit.declarations.size() == 1);
  check_messages(pep10, ArrayTooLarge, ArrayTooLarge);
}

TEST_CASE("C parser diagnoses invalid parameters",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "void d(int x, int x); void m(int, void); void s(static int);\n"
                                      "int o[static 3]; void pa(int a[2][const 3]); void pb(int (*a)[static 3]);\n"
                                      "void pc(int a[static]);\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, to_string(DuplicateParameter, "x"), VoidParameter, ParameterStorage, MisplacedBracketKeyword,
                 MisplacedBracketKeyword, MisplacedBracketKeyword, StaticWithoutBound);
}
