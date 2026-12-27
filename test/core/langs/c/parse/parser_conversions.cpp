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
#include <string_view>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser types size queries", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "typedef int *Row[2]; const restrict Row row; int one;\n"
                                        "unsigned sq = sizeof(int (*)[3]), sr = sizeof row, ss = alignof(long);\n"
                                        "unsigned st = sizeof(Row) * 2, su = sizeof (one) + 1;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 7);
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    // A size query is a size_t rvalue. 'sizeof' gives an array operand the size of the whole array, and accepts a
    // parenthesized type name or expression.
    const auto query_of = [&](const Expression &expression) -> const SizeQueryExpression & {
      return std::get<SizeQueryExpression>(expression.node);
    };
    CHECK(init("sq").type == QualifiedType{ctx.builtin_types().size_type(), {}});
    CHECK(query_of(init("sq")).value == layout.ptr_t.size);
    CHECK(query_of(init("sr")).value == 2u * layout.ptr_t.size);
    CHECK(query_of(init("ss")).value == layout.long_t.align);
    CHECK(query_of(init("ss")).op == SizeQueryOp::Alignof);
    CHECK_FALSE(query_of(init("sq")).operand);
    CHECK(query_of(init("sr")).operand);
    CHECK(query_of(*std::get<BinaryExpression>(init("st").node).lhs).value == 2u * layout.ptr_t.size);
    CHECK(query_of(*std::get<BinaryExpression>(init("su").node).lhs).value == layout.int_t.size);
  }
}

TEST_CASE("C parser decays arrays and functions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3]; int fn(void), (*pd)(void);\n"
                                        "int **da = x; unsigned dc = sizeof((1, x)), dd = sizeof((1, fn));\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 6);
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    // An array or function decays to an rvalue pointer in an initializer and in the right operand of a comma.
    const auto decay_of = [&](const Expression &decayed, std::string_view name) -> const Conversion & {
      CHECK(decayed.category == ValueCategory::RValue);
      CHECK(decayed.type == decl(name).type);
      return std::get<Conversion>(decayed.node);
    };
    const auto &array_decay = decay_of(initializer_of(decl("da")), "da");
    CHECK(array_decay.kind == ConversionKind::Decay);
    CHECK(array_decay.operand->category == ValueCategory::LValue);
    CHECK(decay_of(*comma_in_parentheses(sizeof_operand_of(decl("dc"))).rhs, "da").kind == ConversionKind::Decay);
    CHECK(decay_of(*comma_in_parentheses(sizeof_operand_of(decl("dd"))).rhs, "pd").kind == ConversionKind::Decay);
  }
}

TEST_CASE("C parser types casts", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int one = 42, mat[3]; short sh;\n"
                                        "unsigned ya = sizeof((const long)one + 1); long yb = (unsigned char)300;\n"
                                        "unsigned yc = sizeof((int)(short)-sh), yd = sizeof(((void)one, 2));\n"
                                        "unsigned ye = sizeof((one ? (void)0 : (void)1, 2));\n"
                                        "unsigned ce = sizeof((long)mat);\n"
                                        "unsigned cf = sizeof((char *)one); int *cg = (int *)1;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 11);
    const auto &builtins = ctx.builtin_types();
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // A cast yields an rvalue of its type without qualifiers. It converts its operand to an rvalue first, binds tighter
    // than a binary operator, groups to the right, and accepts void.
    const auto cast_of = [&](const Expression &cast, TypeRef type) -> const Conversion & {
      CHECK(cast.category == ValueCategory::RValue);
      CHECK(cast.type == QualifiedType{type, {}});
      CHECK(std::get<Conversion>(cast.node).kind == ConversionKind::Explicit);
      return std::get<Conversion>(cast.node);
    };
    const auto &to_long =
        cast_of(*std::get<BinaryExpression>(sizeof_operand("ya").node).lhs, builtins.get(IntKind::Long));
    CHECK(std::get<Conversion>(to_long.operand->node).kind == ConversionKind::Implicit);
    const auto &narrowed = cast_of(unconverted(initializer_of(decl("yb"))), builtins.get(IntKind::UChar));
    CHECK(std::get<IntegerConstant>(narrowed.operand->node).value == 300);
    const auto &outer = cast_of(sizeof_operand("yc"), builtins.get(IntKind::Int));
    cast_of(*outer.operand, builtins.get(IntKind::Short));
    cast_of(*comma_in_parentheses(sizeof_operand("yd")).lhs, builtins.get(BuiltinKind::Void));
    CHECK(comma_in_parentheses(sizeof_operand("ye")).lhs->type == QualifiedType{builtins.get(BuiltinKind::Void), {}});
    // An array operand decays before the cast. An integer constant cast to a pointer type is an address constant (C23
    // 6.6p11).
    CHECK(sizeof_operand("ce").type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(std::get<Conversion>(std::get<Conversion>(sizeof_operand("ce").node).operand->node).kind ==
          ConversionKind::Decay);
    CHECK(sizeof_operand("cf").type ==
          QualifiedType{ctx.types().pointer_to({builtins.get(BuiltinKind::Char), {}}), {}});
    CHECK(decl("cg").initializer);
  }
}

TEST_CASE("C parser types address and indirection operators", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3], mat[3]; int fn(void), one = 42; void *volatile *v;\n"
                                        "int *pa = &one, **pb = &pa, (*pd)(void) = &fn, (*pe)(void) = *fn;\n"
                                        "unsigned pc = sizeof(*pa), pg = sizeof(**x + 1), ph = sizeof((**v, 2));\n"
                                        "int (*pf)[3] = &*&mat; unsigned vq = sizeof(&**v);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 14);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto init = [&](std::string_view name) -> const Expression & { return initializer_of(decl(name)); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // '&' yields an rvalue pointer to its operand, without converting the operand. '*' yields an lvalue for an object,
    // a function designator for a function, and an rvalue for void.
    const auto address_of = [&](std::string_view name) -> const AddressOfExpression & {
      return std::get<AddressOfExpression>(init(name).node);
    };
    CHECK(init("pa").type == decl("pa").type);
    CHECK(address_of("pa").operand->category == ValueCategory::LValue);
    CHECK(address_of("pb").operand->type == decl("pa").type);
    const auto &dereferenced = sizeof_operand("pc");
    CHECK(dereferenced.category == ValueCategory::LValue);
    CHECK(dereferenced.type == int_type);
    CHECK(std::holds_alternative<IndirectionExpression>(dereferenced.node));
    CHECK(address_of("pd").operand->category == ValueCategory::FunctionDesignator);
    const auto &through = *std::get<Conversion>(init("pe").node).operand;
    CHECK(through.category == ValueCategory::FunctionDesignator);
    CHECK(through.type == decl("fn").type);
    CHECK(address_of("pf").operand->category == ValueCategory::LValue);
    CHECK(init("pf").type == decl("pf").type);
    CHECK(std::holds_alternative<IndirectionExpression>(
        unconverted(*std::get<BinaryExpression>(sizeof_operand("pg").node).lhs).node));
    CHECK(comma_in_parentheses(sizeof_operand("ph")).lhs->category == ValueCategory::RValue);
    CHECK(comma_in_parentheses(sizeof_operand("ph")).lhs->type.type == TypeRef{builtins.get(BuiltinKind::Void)});
    // '&' accepts the result of '*' even when it is an rvalue, and keeps both nodes.
    const auto &void_address = std::get<AddressOfExpression>(sizeof_operand("vq").node);
    CHECK(sizeof_operand("vq").category == ValueCategory::RValue);
    CHECK(void_address.operand->category == ValueCategory::RValue);
    CHECK(std::holds_alternative<IndirectionExpression>(void_address.operand->node));
  }
}

TEST_CASE("C parser converts pointer initializers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int one; int *pn = 0, *pq = &(one), *pw = (&one);\n"
                                        "const void *pz = &one; int *py = (void *)&one;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 6);
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    // A pointer initializer converts to the type of its object.
    CHECK(initializer_of(decl("pz")).type == decl("pz").type);
    CHECK(initializer_of(decl("py")).type == decl("py").type);
  }
}

TEST_CASE("C parser recognizes null pointer constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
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
}

TEST_CASE("C parser types pointer arithmetic", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3], mat[3], *pa; short sh;\n"
                                        "unsigned ad = sizeof(mat + 1), ag = sizeof(*(x + 1));\n"
                                        "unsigned ai = sizeof(pa -= sh), ak = sizeof(mat - mat);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 8);
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // Pointer arithmetic decays an array operand and yields the pointer type, as does a compound assignment on a
    // pointer.
    const QualifiedType int_pointer{ctx.types().pointer_to({ctx.builtin_types().get(IntKind::Int), {}}), {}};
    CHECK(sizeof_operand("ad").type == int_pointer);
    CHECK(std::get<Conversion>(std::get<BinaryExpression>(sizeof_operand("ad").node).lhs->node).kind ==
          ConversionKind::Decay);
    CHECK(sizeof_operand("ak").type == QualifiedType{ctx.builtin_types().ptrdiff_type(), {}});
    CHECK(std::get<Conversion>(std::get<BinaryExpression>(sizeof_operand("ak").node).rhs->node).kind ==
          ConversionKind::Decay);
    CHECK(sizeof_operand("ag").type == int_pointer);
    CHECK(sizeof_operand("ag").category == ValueCategory::LValue);
    CHECK(std::get<AssignmentExpression>(sizeof_operand("ai").node).computation_result == decl("pa").type.type);
  }
}

TEST_CASE("C parser types subscripts", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3], mat[3];\n"
                                        "unsigned sa = sizeof(mat[1]), sb = sizeof(1[mat]), sc = sizeof(x[1][2]);\n"
                                        "unsigned sd = sizeof(&mat[1]);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 6);
    const QualifiedType int_type{ctx.builtin_types().get(IntKind::Int), {}};
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    // A subscript is the indirection of a sum whose pointer operand comes first or second. A subscript can be
    // subscripted again.
    const auto sum_of = [&](std::string_view name) -> const BinaryExpression & {
      return std::get<BinaryExpression>(std::get<IndirectionExpression>(sizeof_operand(name).node).operand->node);
    };
    CHECK(sizeof_operand("sa").type == int_type);
    CHECK(sizeof_operand("sa").category == ValueCategory::LValue);
    CHECK(sum_of("sa").op == expr::BinaryOp::Add);
    CHECK(std::get<Conversion>(sum_of("sa").lhs->node).kind == ConversionKind::Decay);
    CHECK(std::get<Conversion>(sum_of("sb").rhs->node).kind == ConversionKind::Decay);
    CHECK(sizeof_operand("sc").type == int_type);
    CHECK(std::get<AddressOfExpression>(sizeof_operand("sd").node).operand->type == int_type);
  }
}

TEST_CASE("C parser types function calls", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "short sh; float fl; int *ip; long lg;\n"
                                        "int fn(void), take(long, int *), (*fp)(long, int *), vary(int, ...);\n"
                                        "int (*table[2])(void);\n"
                                        "unsigned ka = sizeof(fn()), kb = sizeof(take(sh, 0));\n"
                                        "unsigned kc = sizeof((*fp)(1, ip)), kd = sizeof(fp(lg, ip));\n"
                                        "unsigned ke = sizeof(vary(1, sh, fl, ip)), kf = sizeof(table[1]());\n");
    REQUIRE_FALSE(ctx.has_errors());
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto call_of = [&](std::string_view name) -> const CallExpression & {
      return std::get<CallExpression>(sizeof_operand_of(find_declaration(ctx, unit, name)).node);
    };
    const auto argument_type = [&](std::string_view name, std::size_t index) {
      return call_of(name).arguments[index]->type.type;
    };
    // A call is an rvalue of the result type, and its callee is a pointer to function.
    const auto &call = sizeof_operand_of(find_declaration(ctx, unit, "ka"));
    CHECK(call.type == int_type);
    CHECK(call.category == ValueCategory::RValue);
    CHECK(call_of("ka").callee->type.type == TypeRef{ctx.types().pointer_to(find_declaration(ctx, unit, "fn").type)});
    CHECK(call_of("ka").arguments.empty());
    // An argument converts to its parameter type, so a null pointer constant becomes a pointer.
    CHECK(argument_type("kb", 0) == TypeRef{builtins.get(IntKind::Long)});
    CHECK(argument_type("kb", 1) == find_declaration(ctx, unit, "ip").type.type);
    // A callee can be a dereferenced, named, or subscripted pointer to function.
    CHECK(call_of("kc").callee->type == find_declaration(ctx, unit, "fp").type);
    CHECK(call_of("kd").callee->type == find_declaration(ctx, unit, "fp").type);
    CHECK(sizeof_operand_of(find_declaration(ctx, unit, "kf")).type == int_type);
    // A trailing argument has the type its default argument promotion produces.
    CHECK(argument_type("ke", 0) == int_type.type);
    CHECK(argument_type("ke", 1) == int_type.type);
    CHECK(argument_type("ke", 2) == TypeRef{builtins.get(BuiltinKind::Double)});
    CHECK(argument_type("ke", 3) == find_declaration(ctx, unit, "ip").type.type);
  }
}

TEST_CASE("C parser promotes the arguments of an unprototyped call",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileOptions options;
  options.std = CStd::C17;
  CompileContext ctx(rv32_data_layout(), options);
  const auto unit = parse_source(ctx, "short sh; float fl; int legacy();\nunsigned ka = sizeof(legacy(sh, fl, 1));\n"
                                      "struct S; struct S *sp; unsigned kb = sizeof(legacy(*sp));\n");
  // An argument without a parameter still needs a complete type.
  const std::array messages{to_string(ParseErrorCode::InvalidArgument)};
  check_messages(ctx, messages);
  const auto &call = std::get<CallExpression>(sizeof_operand_of(find_declaration(ctx, unit, "ka")).node);
  REQUIRE(call.arguments.size() == 3);
  CHECK(call.arguments[0]->type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
  CHECK(call.arguments[1]->type.type == TypeRef{ctx.builtin_types().get(BuiltinKind::Double)});
}

TEST_CASE("C parser compares and tests pointers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *pa, (*pd)(void), mat[3];\n"
                                        "unsigned ea = sizeof(pa == 0), eb = sizeof(0 == pa), ed = sizeof(!pa);\n"
                                        "unsigned ef = sizeof(mat ? 1 : 2);\n"
                                        "unsigned eg = sizeof(pd == (void *)0);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 8);
    const QualifiedType int_type{ctx.builtin_types().get(IntKind::Int), {}};
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // An equality operator converts a null pointer constant to the pointer type of the other operand.
    const auto &null_equality = std::get<BinaryExpression>(sizeof_operand("ea").node);
    CHECK(sizeof_operand("ea").type == int_type);
    CHECK(null_equality.rhs->type == decl("pa").type);
    CHECK(std::get<Conversion>(null_equality.rhs->node).kind == ConversionKind::Implicit);
    CHECK(std::get<BinaryExpression>(sizeof_operand("eb").node).lhs->type == decl("pa").type);
    // It does so even when the constant already has pointer type (e.g., (void *)0), as against a function pointer.
    CHECK(std::get<BinaryExpression>(sizeof_operand("eg").node).rhs->type == decl("pd").type);
    // '!' and the condition of '?' accept a pointer, decaying an array.
    CHECK(std::get<UnaryExpression>(sizeof_operand("ed").node).operand->type == decl("pa").type);
    CHECK(sizeof_operand("ef").type == int_type);
    CHECK(std::get<Conversion>(std::get<ConditionalExpression>(sizeof_operand("ef").node).condition->node).kind ==
          ConversionKind::Decay);
  }
}

TEST_CASE("C parser diagnoses invalid size queries and casts", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int sv = sizeof(void); int sw = sizeof(int x); int sy = sizeof(static int);\n"
                                      "int sz = alignof 4; int yz = (int)(void)1;\n"
                                      "struct { int f : 3; } s; int sb = sizeof(s.f);\n"
                                      "typeof(s.f) tb; int *pf = &s.f;\n");
  // The parser keeps each object whose initializer is invalid, and drops tb because its typeof operand is a bit-field.
  REQUIRE(unit.declarations.size() == 8);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(InvalidSizeOperand, "sizeof"),
      to_string(NameInTypeName, "x"),
      to_string(StorageInTypeName),
      to_string(ExpectedTypeName),
      to_string(InvalidCast),
      to_string(SizeofTypeofBitField, "sizeof"),
      to_string(SizeofTypeofBitField, "typeof"),
      to_string(InvalidOperand, "&"),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid calls", "[scope:core][scope:core.langs][kind:int][arch:*]") {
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
  using enum ParseErrorCode;
  const std::array messages{
      to_string(NotCallable),     to_string(TooFewArguments),    to_string(TooManyArguments),
      to_string(InvalidArgument), to_string(InvalidArgument),    to_string(ExpectedRightParen),
      to_string(ExpectedExpression), to_string(IncompleteReturn),   to_string(InvalidArgument),
      to_string(InvalidArgument),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid pointer operands", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int qa; int *nr;\n"
                                      "int ph = &1; int pi = *1; int ig = (qa = nr);\n"
                                      "int *nv = nr + nr; int sx = qa[1]; int sy = nr[1; int tz = nr == 1;\n"
                                      "int fs = nr[1.0]; int vs = ((void *)0)[0];\n"
                                      "struct S { int x; } s; struct F; struct F *fp;\n"
                                      "int um = s.y; int ms = sizeof(qa->x); int mi = sizeof(fp->x);\n");
  // The parser keeps qa, nr, s, fp, and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 16);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(InvalidOperand, "&"),   to_string(InvalidOperand, "*"), to_string(InvalidAssignment),
      to_string(InvalidOperands, "+"),  to_string(InvalidSubscript),    to_string(ExpectedRightBracket),
      to_string(InvalidOperands, "=="), to_string(InvalidSubscript),    to_string(InvalidSubscript),
      to_string(UnknownMember, "y"),    to_string(InvalidMemberAccess), to_string(InvalidMemberAccess),
  };
  check_messages(ctx, messages);
}
