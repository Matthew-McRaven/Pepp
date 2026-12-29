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
#include <string_view>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser recognizes null pointer constants",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int *z1 = 0, *z2 = (void *)0, *z3 = ((void *)(1 - 1)), *z4 = (void *)0L;\n"
                                      "char *y1 = (char *)0; void *y2 = (void *)1, *y4 = (void *)(void *)0;\n"
                                      "const void *y3 = (const void *)0;\n"
                                      "unsigned wa = sizeof(1), wc = sizeof(0.0);\n");
  REQUIRE_FALSE(ctx.has_errors());
  REQUIRE(unit.declarations.size() == 10);
  const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
  // Not null pointer constants: a qualified pointee, a nonzero value, a nested cast, and a floating zero.
  for (const auto *name : {"z1", "z2", "z3", "z4"})
    CHECK(is_null_pointer_constant(ignore_implicit_conversion(initializer_of(decl(name)))));
  for (const auto *name : {"y1", "y2", "y3", "y4"})
    CHECK_FALSE(is_null_pointer_constant(ignore_implicit_conversion(initializer_of(decl(name)))));
  for (const auto *name : {"wa", "wc"}) CHECK_FALSE(is_null_pointer_constant(sizeof_operand_of(decl(name))));
}

TEST_CASE("C parser promotes the arguments of an unprototyped call",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileOptions options;
  options.std = LangStandard::C17;
  CompileContext ctx(rv32_data_layout(), options);
  const auto unit = parse_source(ctx, "short sh; float fl; int legacy();\nunsigned ka = sizeof(legacy(sh, fl, 1));\n"
                                      "struct S; struct S *sp; unsigned kb = sizeof(legacy(*sp));\n");
  // An argument without a parameter still needs a complete type.
  check_messages(ctx, InvalidArgument);
  const auto &call = std::get<CallExpression>(sizeof_operand_of(find_declaration(ctx, unit, "ka")).node);
  REQUIRE(call.arguments.size() == 3);
  CHECK(call.arguments[0]->type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
  CHECK(call.arguments[1]->type.type == TypeRef{ctx.builtin_types().get(BuiltinKind::Double)});
}

TEST_CASE("C parser diagnoses invalid sizeof and alignof operands and casts",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int sv = sizeof(void); int sw = sizeof(int x); int sy = sizeof(static int);\n"
                                      "int sz = alignof 4; int yz = (int)(void)1;\n"
                                      "struct { int f : 3; } s; int sb = sizeof(s.f);\n"
                                      "typeof(s.f) tb; int *pf = &s.f;\n");
  // The parser keeps each object whose initializer is invalid, and drops tb because its typeof operand is a bit-field.
  REQUIRE(unit.declarations.size() == 8);
  check_messages(ctx, to_string(InvalidSizeOperand, "sizeof"), to_string(NameInTypeName, "x"), StorageInTypeName,
                 ExpectedTypeName, InvalidCast, to_string(SizeofTypeofBitField, "sizeof"),
                 to_string(SizeofTypeofBitField, "typeof"), to_string(InvalidOperand, "&"));
}

TEST_CASE("C parser diagnoses invalid calls",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int qa; int *nr; void nothing(void); int take(int, int *);\n"
                        "int ca = qa(); int cb = take(1); int cc = take(1, nr, 2);\n"
                        "int cd = take(nr, nr); int ce = take(1, nothing());\n"
                        "int cf = take(1, nr; int cg = take(1, );\n"
                        "struct S; struct S make(void); struct S *sp; int ts(struct S), tv(int, ...);\n"
                        "int ch = sizeof(make()); int ci = sizeof(ts(*sp)); int cj = sizeof(tv(1, *sp));\n");
  // The parser keeps qa, nr, nothing, take, make, sp, ts, tv, and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 18);
  check_messages(ctx, NotCallable, TooFewArguments, TooManyArguments, InvalidArgument, InvalidArgument,
                 ExpectedRightParen, ExpectedExpression, IncompleteReturn, InvalidArgument, InvalidArgument);
}

TEST_CASE("C parser diagnoses invalid pointer operands",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int qa; int *nr;\n"
                                      "int ph = &1; int pi = *1;\n"
                                      "int *nv = nr + nr; int sx = qa[1]; int sy = nr[1; int tz = nr == 1;\n"
                                      "int fs = nr[1.0]; int vs = ((void *)0)[0];\n"
                                      "struct S { int x; } s; struct F; struct F *fp;\n"
                                      "int um = s.y; int ms = sizeof(qa->x); int mi = sizeof(fp->x);\n");
  // The parser keeps qa, nr, s, fp, and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 15);
  check_messages(ctx, to_string(InvalidOperand, "&"), to_string(InvalidOperand, "*"),
                 to_string(InvalidBinaryOperands, "+"), InvalidSubscript, ExpectedRightBracket,
                 to_string(InvalidBinaryOperands, "=="), InvalidSubscript, InvalidSubscript,
                 to_string(UnknownMember, "y"), InvalidMemberAccess, InvalidMemberAccess);
}
