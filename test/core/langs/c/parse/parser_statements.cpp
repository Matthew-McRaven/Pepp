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
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser reads function definitions with return statements",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  const auto unit = parse_source(ctx, "char *x; long f(int, int x) { return x; } void g(void) { return; }\n"
                                      "int h(int a[3]) { return sizeof(typeof(a)); }\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto value_of = [&](std::string_view name) {
    const auto &body = find_declaration(ctx, unit, name).body;
    REQUIRE(body);
    REQUIRE(body->statements.size() == 1);
    return std::get<ReturnStatement>(body->statements.front().node).value;
  };
  const auto &builtins = ctx.builtin_types();

  // 'x' in 'f' is the parameter, not the file-scope object, and 'return' converts its value to long.
  const auto f_value = value_of("f");
  REQUIRE(f_value);
  CHECK(f_value->type.type == TypeRef{builtins.get(IntKind::Long)});
  const auto &operand = unconverted(*f_value);
  CHECK(operand.type.type == TypeRef{builtins.get(IntKind::Int)});
  CHECK(std::get<IdentifierReference>(operand.node).name == find_declaration(ctx, unit, "f").parameters[1].name);

  CHECK_FALSE(value_of("g"));

  // 'typeof' applied to an array parameter yields the adjusted pointer type (C23 6.7.2.5p4, footnote 157).
  const auto h_value = value_of("h");
  REQUIRE(h_value);
  const auto int_pointer = ctx.types().pointer_to({builtins.get(IntKind::Int), {}});
  CHECK(std::get<SizeQueryExpression>(unconverted(*h_value).node).operand_type.type == TypeRef{int_pointer});
}

TEST_CASE("C parser rejects invalid function definitions and resumes",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  const auto unit = parse_source(ctx, "void v(void) { return 1; } int m(void) { return; }\n"
                                      "int *p(int q) { return 1; } int s(void) { ; } int t(void) { return 0 }\n"
                                      "typedef int F(void) {} int k = sizeof q;\n"
                                      "int last(void) { return 0; } int e(void) { return 0;");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(ReturnHasExpression),    to_string(ReturnMissingExpression), to_string(InvalidReturnValue),
      to_string(UnsupportedStatement),   to_string(ExpectedSemicolon),       to_string(ExpectedSemicolon),
      to_string(UnknownIdentifier, "q"), to_string(ExpectedRightBrace),
  };
  check_messages(ctx, messages);
  // The parser keeps the declaration of a rejected definition, without a body.
  REQUIRE(unit.declarations.size() == 8);
  for (const auto &declaration : unit.declarations)
    CHECK(declaration.body.has_value() == (ctx.idents().text(declaration.name) == "last"));
}

TEST_CASE("C parser rejects incomplete types in a function definition",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  // A prototype, unlike a definition, may name incomplete types.
  const auto unit = parse_source(ctx, "struct S; struct S d(struct S);\n"
                                      "void a(int i, struct S) {} struct S r(void) {}\n");
  using enum ParseErrorCode;
  check_messages(ctx, std::array{to_string(IncompleteParameter), to_string(IncompleteReturn)});
  REQUIRE(unit.declarations.size() == 3);
  for (const auto &declaration : unit.declarations) CHECK_FALSE(declaration.body);
}
