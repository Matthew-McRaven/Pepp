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

#include <array>
#include <catch/catch.hpp>
#include <optional>
#include <vector>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser derives pointer and array types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3], (*p)[3], grid[2][3], *q, i, open[];\n"
                                        "typedef int *Row[2]; const restrict Row row; void *volatile *v;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 8);
    const auto &builtins = ctx.builtin_types();
    auto &types = ctx.types();
    const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
      return QualifiedType{*types.array_of(element, count), {}};
    };
    const auto pointer_to = [&](QualifiedType pointee) { return QualifiedType{types.pointer_to(pointee), {}}; };
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    CHECK(unit.declarations[0].type == array_of(pointer_to(int_type), 3));
    CHECK(unit.declarations[1].type == pointer_to(array_of(int_type, 3)));
    CHECK(unit.declarations[2].type == array_of(array_of(int_type, 3), 2));
    CHECK(unit.declarations[3].type == pointer_to(int_type));
    CHECK(unit.declarations[4].type == int_type);
    CHECK(unit.declarations[5].type == array_of(int_type, std::nullopt));
    CHECK(unit.declarations[6].type ==
          array_of({pointer_to(int_type).type, {.is_const = true, .is_restrict = true}}, 2));
    const auto void_pointer = pointer_to({builtins.get(BuiltinKind::Void), {}});
    CHECK(unit.declarations[7].type == pointer_to({void_pointer.type, {.is_volatile = true}}));
  }
}

TEST_CASE("C parser derives function types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "typedef const unsigned long Fixed;\n"
                          "int fn(void), *get(), (*op[2])(void); typedef int F(void); F h;\n"
                          "int (*binary)(int, int), take(int a[4], void g(void), register const char *s),\n"
                          "    many(int (Fixed), int (*)[3], int[], ...),\n"
                          "    pick(int a[static 2], int b[const], int c[const restrict 3][4]);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 8);
    const auto &builtins = ctx.builtin_types();
    auto &types = ctx.types();
    const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
      return QualifiedType{*types.array_of(element, count), {}};
    };
    const auto pointer_to = [&](QualifiedType pointee) { return QualifiedType{types.pointer_to(pointee), {}}; };
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto function = [&](QualifiedType result, std::vector<TypeRef> parameters = {},
                              Prototype prototype = Prototype::Fixed) {
      return QualifiedType{*types.function_of(result, parameters, prototype), {}};
    };
    CHECK(unit.declarations[0].type == function(int_type));
    CHECK(unit.declarations[1].type == function(pointer_to(int_type)));
    CHECK(unit.declarations[2].type == array_of(pointer_to(function(int_type)), 2));
    CHECK(unit.declarations[3].type == function(int_type));
    CHECK(unit.declarations[4].type == pointer_to(function(int_type, {int_type.type, int_type.type})));
    CHECK(unit.declarations[4].parameters.empty());
    const auto char_pointer = pointer_to({builtins.get(BuiltinKind::Char), {.is_const = true}});
    const auto callback = pointer_to(function({builtins.get(BuiltinKind::Void), {}}));
    CHECK(unit.declarations[5].type ==
          function(int_type, {pointer_to(int_type).type, callback.type, char_pointer.type}));
    REQUIRE(unit.declarations[5].parameters.size() == 3);
    CHECK(ctx.idents().text(unit.declarations[5].parameters[0].name) == "a");
    const auto taker = pointer_to(function(int_type, {TypeRef{builtins.get(IntKind::ULong)}}));
    CHECK(unit.declarations[6].type ==
          function(int_type, {taker.type, pointer_to(array_of(int_type, 3)).type, pointer_to(int_type).type},
                   Prototype::Variadic));
    const auto rows = pointer_to(array_of(int_type, 4));
    CHECK(unit.declarations[7].type ==
          function(int_type, {pointer_to(int_type).type, pointer_to(int_type).type, rows.type}));
    const auto parameters = unit.declarations[7].parameters;
    REQUIRE(parameters.size() == 3);
    CHECK(parameters[0].type == pointer_to(int_type));
    CHECK(parameters[1].type == QualifiedType{pointer_to(int_type).type, {.is_const = true}});
    CHECK(parameters[2].type == QualifiedType{rows.type, {.is_const = true, .is_restrict = true}});
  }
}

TEST_CASE("C parser diagnoses invalid derived types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int f[n]; void v[2]; int z[0]; int h[1.5];\n"
                                      "int w[2](void); int x()[3]; int (*restrict r)(void);\n"
                                      "typedef int F(void); const F k;\n"
                                      "char huge[4294967296];\n");
  CHECK(unit.declarations.empty());
  using enum ParseErrorCode;
  const std::array messages{
      to_string(UnknownIdentifier, "n"), to_string(IncompleteElement),
      to_string(InvalidArrayBound),      to_string(NotConstant),
      to_string(FunctionElement),        to_string(InvalidReturnType),
      to_string(RestrictedObject),       to_string(QualifiedFunction),
      to_string(ArrayTooLarge),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid parameters", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "void d(int x, int x); void m(int, void); void s(static int);\n"
                                      "int o[static 3]; void pa(int a[2][const 3]); void pb(int (*a)[static 3]);\n"
                                      "void pc(int a[static]);\n");
  CHECK(unit.declarations.empty());
  using enum ParseErrorCode;
  const std::array messages{
      to_string(DuplicateParameter, "x"), to_string(VoidParameter),           to_string(ParameterStorage),
      to_string(MisplacedBracketKeyword), to_string(MisplacedBracketKeyword), to_string(MisplacedBracketKeyword),
      to_string(StaticWithoutBound),
  };
  check_messages(ctx, messages);
}
