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
                                      "typedef int F(void); const F k; F *restrict q; F e[2]; F g(void);\n"
                                      "typedef int A[]; typedef A B; B i[2];\n"
                                      "char huge[4294967296];\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, to_string(UnknownIdentifier, "n"), IncompleteElement, InvalidArrayBound, NonIntegerArrayBound,
                 FunctionElement, InvalidReturnType, RestrictedObject, QualifiedFunction, RestrictedObject,
                 FunctionElement, InvalidReturnType, IncompleteElement, ArrayTooLarge);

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

TEST_CASE("C parser accepts variably modified types at block and prototype scope",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  // A variable size in a prototype counts as '*' (C23 6.7.6.2p5), so every declaration of f but the third has one type.
  const auto unit = parse_source(ctx, "void f(int n, int a[n][n], int (*b)[n]);\n"
                                      "void f(int n, int a[*][*], int (*b)[*]);\n"
                                      "void f(int n, int (*a)[3], int (*b)[n + 1]);\n"
                                      "void f(int n, int a[static n][n], int b[n + 1][n]) {\n"
                                      "  typedef int T[n]; T *t = a; static int (*s)[n]; int (*c)[4] = t;\n"
                                      "  int (*(*g)(void))[n]; void h(T *, T); int size[_Alignof(T)];"
                                      "  int element[sizeof t[0][0]];\n"
                                      "}\n");
  check_messages(ctx);
  REQUIRE(unit.declarations.size() == 4);
  CHECK(unit.declarations[0].type == unit.declarations[1].type);
  CHECK(unit.declarations[0].type == unit.declarations[3].type);
  const auto &parameters = unit.declarations[3].parameters;
  CHECK_FALSE(parameters[0].variable_length_array);
  // The pointer type drops the outer size, which variable_length_array keeps.
  CHECK(to_string(parameters[1].type, ctx.idents()) == "int (*)[*]");
  CHECK_FALSE(has_unspecified_size(parameters[1].type.type));
  REQUIRE(parameters[1].variable_length_array);
  CHECK(parameters[1].variable_length_array->size_expression);
}

TEST_CASE("C parser diagnoses variably modified types",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("int n; typedef int T[n]; int (*p)[n]; int (*r(void))[n]; int s[*];\n"
                 "struct A { int a[n]; }; struct B { int (*p)[n]; };\n"
                 "void sa(int n, int a[*]) {}\n"
                 "void sb(int n, int (*a)[*]) {}\n"
                 "void sc(int n, int (*g)(int m, int a[*])) {}\n"
                 "typeof((int (*)[n])0) *q;\n",
                 to_string(VariablyModifiedAtFileScope, "T"), to_string(VariablyModifiedAtFileScope, "p"),
                 to_string(VariablyModifiedAtFileScope, "r"), StarOutsidePrototype, VariablyModifiedMember,
                 VariablyModifiedMember, StarOutsidePrototype, StarOutsidePrototype,
                 to_string(VariablyModifiedAtFileScope, "q"));

  check_messages("void f(int n) {\n"
                 "  int a[n];\n"
                 "  int b[2][n];\n"
                 "  static int c[n];\n"
                 "  extern int (*d)[n];\n"
                 "  int (*e(void))[n];\n"
                 "  typedef int T[n]; typedef int T[n];\n"
                 "  constexpr T *g = 0;\n"
                 "  (void)(T){};\n"
                 "  (void)_Generic(1, T *: 1, default: 2);\n"
                 "  int (*h)[*];\n"
                 "  _Static_assert(sizeof(T));\n"
                 "  static int i = sizeof(T);\n"
                 "}\n",
                 to_string(UnsupportedVariableLengthArray, "a"), to_string(UnsupportedVariableLengthArray, "b"),
                 to_string(StaticVariableLengthArray, "c"), VariablyModifiedWithLinkage, VariablyModifiedWithLinkage,
                 to_string(VariablyModifiedTypedefRedefinition, "T"), ConstexprVariablyModified,
                 VariableSizeCompoundLiteral, VariablyModifiedAssociationType, StarOutsidePrototype, NotConstant,
                 NotConstantInitializer);
}
