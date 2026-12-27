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
#include <tuple>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser types integer constants and identifier references",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int fn(void);\n"
                                        "int one = 42, two = 1wb;\n"
                                        "unsigned copy = sizeof(-one); int (*fp)(void) = fn;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 5);
    const QualifiedType int_type{ctx.builtin_types().get(IntKind::Int), {}};
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto init = [&](std::string_view name) -> const Expression & { return initializer_of(decl(name)); };
    const auto &one = init("one");
    CHECK(std::get<IntegerConstant>(one.node).value == 42);
    CHECK(one.type == int_type);
    CHECK(one.category == ValueCategory::RValue);
    CHECK(one.site.location.span.lower() == support::Location(1, 10));
    // An initializer converts to the object's type.
    const auto &two = init("two");
    CHECK(two.type == int_type);
    CHECK(std::get<Conversion>(two.node).kind == ConversionKind::Implicit);
    CHECK(std::get<IntegerConstant>(unconverted(two).node).value == 1);
    CHECK(unconverted(two).type.type == TypeRef{ctx.builtin_types().get(BitIntType{2, false})});
    // A unary operator reads an object lvalue as a value, and an initializer decays a function designator to a pointer.
    const auto &copy = *std::get<UnaryExpression>(sizeof_operand_of(decl("copy")).node).operand;
    CHECK(copy.type == int_type);
    CHECK(copy.category == ValueCategory::RValue);
    const auto &object = unconverted(copy);
    CHECK(object.category == ValueCategory::LValue);
    CHECK(std::get<IdentifierReference>(object.node).name == decl("one").name);
    CHECK(std::get<IdentifierReference>(object.node).entity == decl("one").entity);
    CHECK(init("fp").category == ValueCategory::RValue);
    CHECK(init("fp").type == decl("fp").type);
    const auto &decayed = std::get<Conversion>(init("fp").node);
    CHECK(decayed.kind == ConversionKind::Decay);
    CHECK(decayed.operand->type == decl("fn").type);
    CHECK(decayed.operand->category == ValueCategory::FunctionDesignator);
  }
}

TEST_CASE("C parser types binary expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "int sum = 1 + 2 * 3, diff = 8 - 3 - 2, cmp = 1u < 2L, shl = 1 << 2L; long wide = 1 + 2L;\n"
                          "const int cn = 4; unsigned rd = sizeof(cn + 1);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 7);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    // Multiplication binds tighter than addition, and subtraction groups to the left. The tree keeps each operation.
    const auto operands = [&](std::string_view name) {
      const auto &binary = std::get<BinaryExpression>(init(name).node);
      return std::tuple{binary.op, binary.lhs, binary.rhs};
    };
    const auto [sum_op, sum_lhs, sum_rhs] = operands("sum");
    CHECK(sum_op == expr::BinaryOp::Add);
    CHECK(std::get<IntegerConstant>(sum_lhs->node).value == 1);
    const auto &product = std::get<BinaryExpression>(sum_rhs->node);
    CHECK(product.op == expr::BinaryOp::Multiply);
    CHECK(std::get<IntegerConstant>(product.rhs->node).value == 3);
    const auto [diff_op, diff_lhs, diff_rhs] = operands("diff");
    CHECK(diff_op == expr::BinaryOp::Subtract);
    CHECK(std::get<BinaryExpression>(diff_lhs->node).op == expr::BinaryOp::Subtract);
    CHECK(std::get<IntegerConstant>(diff_rhs->node).value == 2);
    // A binary operation is an rvalue. Its type is the common type (wide), int (cmp), or the promoted left operand
    // (shl). Each operand converts to the common type (wide, cmp).
    CHECK(init("sum").type == int_type);
    CHECK(init("sum").category == ValueCategory::RValue);
    CHECK(init("wide").type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(init("cmp").type == int_type);
    CHECK(init("shl").type == int_type);
    const auto &compared = std::get<BinaryExpression>(init("cmp").node);
    const auto common = usual_arithmetic_type(builtins.get(IntKind::UInt), builtins.get(IntKind::Long), builtins);
    CHECK(compared.lhs->type.type == *common);
    CHECK(compared.rhs->type.type == *common);
    CHECK(std::get<Conversion>(compared.lhs->node).operand->type.type == TypeRef{builtins.get(IntKind::UInt)});
    const auto &widened = std::get<BinaryExpression>(init("wide").node);
    CHECK(std::get<Conversion>(widened.lhs->node).kind == ConversionKind::Implicit);
    CHECK(std::get<Conversion>(widened.lhs->node).operand->type == int_type);
    CHECK_FALSE(std::holds_alternative<Conversion>(widened.rhs->node));
    // Reading a const object gives an unqualified rvalue.
    const auto &read = *std::get<BinaryExpression>(sizeof_operand_of(find_declaration(ctx, unit, "rd")).node).lhs;
    CHECK(read.type == int_type);
    CHECK(read.category == ValueCategory::RValue);
    CHECK(unconverted(read).type.qualifiers.is_const);
  }
}

TEST_CASE("C parser types unary and parenthesized expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int one = 42; short sh;\n"
                                        "int neg = -1, flip = ~1u, nt = !2L, grp = (1 + 2) * 3, mix = -1 + 2;\n"
                                        "unsigned pv = sizeof((one)), pr = sizeof(-sh);\n"
                                        "struct { unsigned u : 16; _BitInt(7) b : 2; } s;\n"
                                        "unsigned pu = sizeof(-s.u), pb = sizeof(-s.b);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 12);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    // A unary operation yields the promoted operand type ('!' yields int) and groups before a binary operator.
    const auto unary_in = [](const Expression &expression) -> const UnaryExpression & {
      return std::get<UnaryExpression>(expression.node);
    };
    CHECK(unary_in(init("neg")).op == expr::UnaryOp::Minus);
    CHECK(init("neg").type == int_type);
    CHECK(unary_in(init("neg")).operand->type == int_type);
    CHECK(unconverted(init("flip")).type.type == TypeRef{builtins.get(IntKind::UInt)});
    CHECK(init("nt").type == int_type);
    CHECK(unary_in(init("nt")).operand->type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(sizeof_operand("pr").type == int_type);
    CHECK(std::get<Conversion>(unary_in(sizeof_operand("pr")).operand->node).operand->type.type ==
          TypeRef{builtins.get(IntKind::Short)});
    CHECK(std::holds_alternative<UnaryExpression>(std::get<BinaryExpression>(init("mix").node).lhs->node));
    // A bit-field promotes by its width (C23 6.3.1.1p2), so an unsigned 16-bit field fits in int only if int is wider
    // than 16 bits. A _BitInt bit-field keeps its declared type.
    const auto promoted = layout.int_spec(IntKind::Int).size > 2 ? IntKind::Int : IntKind::UInt;
    CHECK(sizeof_operand("pu").type.type == TypeRef{builtins.get(promoted)});
    CHECK(sizeof_operand("pb").type.type == TypeRef{ctx.builtin_types().get(BitIntType{7, false})});
    // Parentheses keep the type and category of the expression inside.
    const auto &group = *std::get<BinaryExpression>(init("grp").node).lhs;
    CHECK(group.type == int_type);
    CHECK(group.category == ValueCategory::RValue);
    CHECK(std::get<BinaryExpression>(std::get<ParenthesizedExpression>(group.node).inner->node).op ==
          expr::BinaryOp::Add);
    const auto &parenthesized_object = sizeof_operand("pv");
    CHECK(parenthesized_object.category == ValueCategory::LValue);
    CHECK(std::holds_alternative<ParenthesizedExpression>(parenthesized_object.node));
  }
}

TEST_CASE("C parser types conditional expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int cd = 1 ? 2 : 3, ce = 0 ? 1 : 2L, cr = 1 ? 2 : 3 ? 4 : 5;\n"
                                        "int cm = 1 ? 2 ? 3 : 4 : 5;\n"
                                        "int *ip; int fn(void), (*fp)(void);\n"
                                        "unsigned kc = sizeof(1 ? ip : 0), kd = sizeof(1 ? (void *)0 : ip);\n"
                                        "unsigned ke = sizeof(1 ? fp : (void *)0), kf = sizeof(1 ? fn : fp);\n"
                                        "struct S { int x; } s; const struct S t; unsigned kg = sizeof(1 ? s : t);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 14);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    // A conditional converts its second and third operands to their common type. A conditional in the last operand
    // nests to the right, and one in the middle operand nests inside the '?' and ':'.
    const auto conditional_in = [](const Expression &expression) -> const ConditionalExpression & {
      return std::get<ConditionalExpression>(unconverted(expression).node);
    };
    CHECK(init("cd").type == int_type);
    CHECK(init("cd").category == ValueCategory::RValue);
    CHECK(unconverted(init("ce")).type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(std::get<Conversion>(conditional_in(init("ce")).when_true->node).operand->type == int_type);
    CHECK_FALSE(std::holds_alternative<Conversion>(conditional_in(init("ce")).when_false->node));
    CHECK(std::holds_alternative<ConditionalExpression>(conditional_in(init("cr")).when_false->node));
    CHECK(std::holds_alternative<IntegerConstant>(conditional_in(init("cr")).when_true->node));
    CHECK(std::holds_alternative<ConditionalExpression>(conditional_in(init("cm")).when_true->node));
    // A null pointer constant, including (void *)0, takes the type of the pointer opposite it, and a function decays.
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    const auto &pointer_type = find_declaration(ctx, unit, "ip").type;
    CHECK(sizeof_operand("kc").type == pointer_type);
    CHECK(std::get<ConditionalExpression>(sizeof_operand("kc").node).when_false->type == pointer_type);
    CHECK(sizeof_operand("kd").type == pointer_type);
    CHECK(sizeof_operand("ke").type == find_declaration(ctx, unit, "fp").type);
    CHECK(sizeof_operand("kf").type == find_declaration(ctx, unit, "fp").type);
    // '?:' yields the unqualified record type of its operands.
    CHECK(sizeof_operand("kg").type == find_declaration(ctx, unit, "s").type);
  }
}

TEST_CASE("C parser types predefined constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "typeof(nullptr) n = (nullptr); int *p = nullptr;\n"
                                        "_Bool b = nullptr, t = true, f = false;\n"
                                        "char ga[true + 1];\n"
                                        "unsigned s = sizeof(nullptr && 1), u = sizeof(!nullptr);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 8);
    const auto &builtins = ctx.builtin_types();
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    CHECK(find_declaration(ctx, unit, "n").type.type == TypeRef{builtins.get(BuiltinKind::NullPtr)});
    CHECK(std::holds_alternative<NullptrConstant>(unconverted(init("p")).node));
    CHECK(std::holds_alternative<NullptrConstant>(unconverted(init("b")).node));
    CHECK(init("t").type.type == TypeRef{builtins.get(BuiltinKind::Bool)});
    CHECK(std::get<IntegerConstant>(init("t").node).value == 1);
    CHECK(std::get<IntegerConstant>(init("f").node).value == 0);
    CHECK(std::get<const ArrayType *>(find_declaration(ctx, unit, "ga").type.type)->count == 2);
  }
}

TEST_CASE("C parser types generic selections", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int n; const int cn = 1; int arr[3]; double d;\n"
                                        "unsigned s1 = sizeof _Generic(arr, int *: n, default: d);\n"
                                        "unsigned s2 = sizeof _Generic(cn, int: n, default: d);\n"
                                        "unsigned s3 = sizeof _Generic(cn, const int: n, default: d);\n"
                                        "char ga[_Generic(n++, int: 2, default: 1 / 0)];\n"
                                        "int *np = _Generic(1, int: 0, default: n);\n"
                                        "double fd = _Generic(1, int: 2.5, default: 3.5);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 10);
    const auto &builtins = ctx.builtin_types();
    const auto operand_of = [&](std::string_view name) -> const Expression & {
      const auto &query = std::get<SizeQueryExpression>(initializer_of(find_declaration(ctx, unit, name)).node);
      REQUIRE(query.operand);
      return *query.operand;
    };
    // Conversion of the controlling expression drops qualifiers and decays an array before matching, so s1 selects
    // 'int *' and s2 selects 'int'. A selection copies the type and category of its result expression, an lvalue here.
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const QualifiedType double_type{builtins.get(BuiltinKind::Double), {}};
    const std::array<std::pair<std::string_view, QualifiedType>, 3> selected{{
        {"s1", int_type},
        {"s2", int_type},
        {"s3", double_type},
    }};
    for (const auto &[name, type] : selected) {
      CAPTURE(name);
      const auto &selection = operand_of(name);
      CHECK(selection.type == type);
      CHECK(selection.category == ValueCategory::LValue);
      CHECK(std::holds_alternative<IdentifierReference>(
          std::get<GenericSelectionExpression>(selection.node).result->node));
    }
    // Neither the controlling expression 'n++' nor the unselected '1 / 0' is evaluated, so the bound is constant.
    CHECK(std::get<const ArrayType *>(find_declaration(ctx, unit, "ga").type.type)->count == 2);
  }
}

TEST_CASE("C parser types assignment expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "int one = 42; short sh;\n"
                          "unsigned at = sizeof(one = 2), au = sizeof(one += 3 * 2), av = sizeof(sh <<= 1L);\n"
                          "unsigned aw = sizeof(one = sh = 3), ax = sizeof(sh += 5L);\n"
                          "struct S { int x; } s; const struct S t; unsigned ay = sizeof(s = t);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 10);
    const auto &builtins = ctx.builtin_types();
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // An assignment stores into its left operand, keeps its compound operator, converts the right operand to the
    // operator's right operand type, and groups to the right. A compound assignment also records its computation types
    // and yields the type of its left operand.
    const auto assignment_of = [&](std::string_view name) -> const AssignmentExpression & {
      return std::get<AssignmentExpression>(sizeof_operand(name).node);
    };
    CHECK_FALSE(assignment_of("at").op);
    CHECK(assignment_of("at").target->category == ValueCategory::LValue);
    CHECK(std::get<IdentifierReference>(assignment_of("at").target->node).name == decl("one").name);
    CHECK(sizeof_operand("at").category == ValueCategory::RValue);
    CHECK(assignment_of("at").computation_lhs == TypeRef{});
    CHECK(assignment_of("au").op == expr::BinaryOp::Add);
    CHECK(std::get<BinaryExpression>(assignment_of("au").value->node).op == expr::BinaryOp::Multiply);
    CHECK(assignment_of("av").op == expr::BinaryOp::ShiftLeft);
    CHECK(assignment_of("av").value->type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(assignment_of("av").computation_lhs == TypeRef{builtins.get(IntKind::Int)});
    CHECK(sizeof_operand("av").type.type == TypeRef{builtins.get(IntKind::Short)});
    CHECK(assignment_of("ax").computation_lhs == TypeRef{builtins.get(IntKind::Long)});
    CHECK(assignment_of("ax").computation_result == TypeRef{builtins.get(IntKind::Long)});
    CHECK(sizeof_operand("ax").type.type == TypeRef{builtins.get(IntKind::Short)});
    const auto &inner = *std::get<Conversion>(assignment_of("aw").value->node).operand;
    CHECK(std::get<IdentifierReference>(std::get<AssignmentExpression>(inner.node).target->node).name ==
          decl("sh").name);
    CHECK(sizeof_operand("ay").type == decl("s").type);
  }
}

TEST_CASE("C parser types increment expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int one; short sh; int *ip;\n"
                                        "unsigned pre = sizeof(++one), post = sizeof(sh--), ptr = sizeof(ip++);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 6);
    const auto &builtins = ctx.builtin_types();
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto increment_of = [&](std::string_view name) -> const IncrementExpression & {
      return std::get<IncrementExpression>(sizeof_operand_of(decl(name)).node);
    };
    // '++E' and 'E--' yield an rvalue of the operand's unqualified type (C23 6.5.3.1p2, 6.5.2.4p2).
    CHECK(increment_of("pre").op == IncrementOp::PrefixIncrement);
    CHECK(increment_of("pre").operand->category == ValueCategory::LValue);
    CHECK(sizeof_operand_of(decl("pre")).category == ValueCategory::RValue);
    CHECK(increment_of("post").op == IncrementOp::PostfixDecrement);
    CHECK(sizeof_operand_of(decl("post")).type.type == TypeRef{builtins.get(IntKind::Short)});
    CHECK(sizeof_operand_of(decl("ptr")).type == decl("ip").type);
    CHECK(increment_of("ptr").computation_result == decl("ip").type.type);
  }
}

TEST_CASE("C parser types member access", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "struct P { int x; struct { union { char c; long deep; }; }; };\n"
                                      "struct P s, make(void); const struct P *cp;\n"
                                      "unsigned da = sizeof(s.x), db = sizeof(cp->deep), dc = sizeof(make().x);\n");
  REQUIRE_FALSE(ctx.has_errors());
  REQUIRE(unit.declarations.size() == 6);
  const auto &builtins = ctx.builtin_types();
  const auto operand = [&](std::string_view name) -> const Expression & {
    return sizeof_operand_of(find_declaration(ctx, unit, name));
  };
  const auto access = [](const Expression &expression) -> const MemberAccessExpression & {
    return std::get<MemberAccessExpression>(expression.node);
  };
  CHECK(operand("da").category == ValueCategory::LValue);
  CHECK(operand("da").type == QualifiedType{builtins.get(IntKind::Int), {}});
  CHECK(ctx.idents().text(access(operand("da")).member->name) == "x");
  CHECK(operand("dc").category == ValueCategory::RValue);
  // 'deep' sits inside two anonymous members, so 'cp->deep' becomes three accesses, each const-qualified like '*cp'.
  CHECK(operand("db").type == QualifiedType{builtins.get(IntKind::Long), {.is_const = true}});
  const auto &in_union = *access(operand("db")).operand;
  CHECK(access(in_union).member->is_anonymous());
  const auto &in_struct = *access(in_union).operand;
  CHECK(access(in_struct).member->is_anonymous());
  CHECK(std::holds_alternative<IndirectionExpression>(access(in_struct).operand->node));
}

TEST_CASE("C parser reads compound literals", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "struct Pt { int x, y; }; int *fp = (int[]){1, 2}; int *fa = &(int){3};\n"
                                      "void f(int n) {\n"
                                      "  int rx = ((struct Pt){.x = 7}).x; unsigned sz = sizeof (int[]){1, 2, 3};\n"
                                      "  int *p = (int[]){n, 3}; int al = (_Alignas(8) int){1};\n"
                                      "  int sb = (int[]){1, 2}[1]; int in = (int){1}++; int pre = ++(int){1};\n"
                                      "}\n");
  CHECK_FALSE(ctx.has_errors());
  const auto &decayed = std::get<CompoundLiteral>(unconverted(initializer_of(find_declaration(ctx, unit, "fp"))).node);
  const auto &addressed = std::get<CompoundLiteral>(
      std::get<AddressOfExpression>(initializer_of(find_declaration(ctx, unit, "fa")).node).operand->node);
  CHECK(decayed.duration == StorageDuration::Static);
  CHECK(addressed.duration == StorageDuration::Static);
  CHECK(decayed.entity != addressed.entity);
  CHECK(initializer_text(*decayed.initializer) == "{0:1,1:2}");
  const auto &body = find_declaration(ctx, unit, "f").body;
  REQUIRE(body);
  const auto local = [&](std::size_t index) -> const Expression & {
    return initializer_of(declarations_in(body->statements[index]).front());
  };
  const auto &aligned = unconverted(local(3));
  CHECK(std::get<CompoundLiteral>(aligned.node).duration == StorageDuration::Automatic);
  CHECK(std::get<CompoundLiteral>(aligned.node).alignment == 8);
  CHECK(aligned.category == ValueCategory::LValue);
  CHECK(std::get<SizeQueryExpression>(unconverted(local(1)).node).value == 12);
  CHECK(std::holds_alternative<MemberAccessExpression>(unconverted(local(0)).node));
}

TEST_CASE("C parser diagnoses invalid compound literals", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "struct Pt { int x, y; }; int nc;\n"
                    "int fv = ((struct Pt){.x = 7}).x; int *bc = (int[]){nc};\n"
                    "int bi = (void){}; int be = (int){1, 2}; int ba = (_Alignas(1) int){1};\n"
                    "int bs = (_Alignas(8) int)1; int bp = ++(int)nc;\n");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(NotConstantInitializer),       to_string(NotConstantInitializer), to_string(InvalidCompoundLiteralType),
      to_string(ExcessInitializers, "scalar"), to_string(AlignasUnderaligned),    to_string(AlignasInTypeName),
      to_string(ExpectedExpression),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser reads compound literal storage classes", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "struct Pt { int x, y; };\n"
                        "int *sa = (static int[]){1}; unsigned ts = sizeof (thread_local int[]){2};\n"
                        "void f(void) {\n"
                        "  static int *sp = (static int[]){1}; int *bs = (static int[]){1, 2};\n"
                        "  int *bt = (static thread_local int[]){7}; int br = (register int){5};\n"
                        "  int cs = (constexpr static int){1}; static_assert((constexpr int){3} == 3);\n"
                        "  enum { E = (constexpr int){4} }; static_assert((constexpr struct Pt){5}.x == 5);\n"
                        "}\n");
  CHECK_FALSE(ctx.has_errors());
  const auto &body = find_declaration(ctx, unit, "f").body;
  REQUIRE(body);
  const auto literal = [&](std::size_t index) -> const CompoundLiteral & {
    const auto &initializer = initializer_of(declarations_in(body->statements[index]).front());
    return std::get<CompoundLiteral>(unconverted(initializer).node);
  };
  CHECK(literal(1).duration == StorageDuration::Static);
  CHECK(literal(2).duration == StorageDuration::Thread);
  CHECK(literal(3).storage == StorageClass::Register);
  CHECK(literal(4).named_constant);
}

TEST_CASE("C parser diagnoses invalid compound literal storage classes",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "int fr = (register int){4};\n"
                    "void g(int n) {\n"
                    "  int *ar = &(register int){5}; int tl = (thread_local int){6}; int sn = (static int){n};\n"
                    "  int cn = (constexpr int){n}; int ss = (static static int){1};\n"
                    "  int lt = (static int thread_local[]){1}; int cv = (constexpr volatile int){1};\n"
                    "  int al = (register _Alignas(8) int){1};\n"
                    "}\n");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(FileScopeRegister),      to_string(AddressOfRegister),      to_string(ThreadLocalNonGlobal),
      to_string(NotConstantInitializer), to_string(NotConstantInitializer), to_string(ConflictingStorage),
      to_string(StorageInTypeName),      to_string(ConstexprInvalidType),   to_string(AlignasRegister),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser rejects a tag in a constexpr compound literal",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "void g(void) {\n"
                    "  int ct = (constexpr struct T { int a; }){1};\n"
                    "  int cb = (constexpr int){sizeof(struct U { int b; })};\n"
                    "}\n");
  using enum ParseErrorCode;
  check_messages(ctx, std::array{to_string(TagInUnderspecifiedDeclaration), to_string(TagInUnderspecifiedDeclaration)});
}

TEST_CASE("C parser gives a compound literal in an underspecified initializer the duration of its scope",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "auto file_literal = &(int){4};\n"
                                      "constexpr int file_register = (register int){4};\n"
                                      "void f(void) { auto block_literal = &(int){5}; }\n");
  // A compound literal outside a function is associated with file scope (C23 6.5.2.5p4), so has static duration (C23
  // 6.2.4p3).
  const auto &file = std::get<AddressOfExpression>(initializer_of(find_declaration(ctx, unit, "file_literal")).node);
  CHECK(std::get<CompoundLiteral>(file.operand->node).duration == StorageDuration::Static);
  const auto &body = find_declaration(ctx, unit, "f").body;
  REQUIRE(body);
  const auto &block = std::get<AddressOfExpression>(
      initializer_of(declarations_in(body->statements.front()).front()).node);
  CHECK(std::get<CompoundLiteral>(block.operand->node).duration == StorageDuration::Automatic);
  check_messages(ctx, std::array{to_string(ParseErrorCode::FileScopeRegister)});
}

TEST_CASE("C parser types comma expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    ctx.vfs().add_file("/r.bin", "ABC");
    const auto unit =
        parse_source(ctx, "int one = 42; short sh;\n"
                          "unsigned ka = sizeof((1, 2L)), kb = sizeof((one, sh, 3)), kc = sizeof((1, one));\n"
                          "unsigned kd = sizeof(1 ? 2, 3L : 4);\n"
                          "int fn(int, int); unsigned ke = sizeof((\n#embed \"/r.bin\"\n)), kf = sizeof(fn(\n"
                          "#embed \"/r.bin\" limit(2)\n));\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 9);
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    // A comma yields an rvalue of its right operand's type after lvalue conversion and decay, and a chain groups to the
    // left. A comma is also valid inside parentheses and as the middle operand of '?:'.
    CHECK(sizeof_operand("ka").type.type == TypeRef{ctx.builtin_types().get(IntKind::Long)});
    CHECK(sizeof_operand("ka").category == ValueCategory::RValue);
    CHECK(std::holds_alternative<CommaExpression>(comma_in_parentheses(sizeof_operand("kb")).lhs->node));
    CHECK(std::holds_alternative<IdentifierReference>(
        std::get<CommaExpression>(comma_in_parentheses(sizeof_operand("kb")).lhs->node).lhs->node));
    CHECK(std::holds_alternative<Conversion>(comma_in_parentheses(sizeof_operand("kc")).rhs->node));
    const auto &conditional = std::get<ConditionalExpression>(unconverted(sizeof_operand("kd")).node);
    CHECK(std::holds_alternative<CommaExpression>(conditional.when_true->node));
    // An #embed resource expands to one integer constant per byte (C23 6.10.3.1p6, p7), so it becomes a comma
    // expression in parentheses and one argument per byte in a call.
    const auto &last = *comma_in_parentheses(sizeof_operand("ke")).rhs;
    CHECK(std::get<IntegerConstant>(last.node).value == 'C');
    const auto &call = std::get<CallExpression>(sizeof_operand("kf").node);
    REQUIRE(call.arguments.size() == 2);
    CHECK(std::get<IntegerConstant>(unconverted(*call.arguments[1]).node).value == 'B');
  }
}

TEST_CASE("C parser diagnoses invalid primary, unary, and binary expressions",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "typedef int T; int re(int); float fv; float fq;\n"
                                      "int ua = nothing; int ub = T;\n"
                                      "int io = re + 1; int fm = fv % 2; int ts = 1 +;\n"
                                      "int ni = ~fq; int mp = (1 + 2;\n");
  // The parser keeps re, fv, fq, and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 10);
  using enum ParseErrorCode;
  // A message quotes an identifier or operator as written.
  const std::array messages{
      to_string(UnknownIdentifier, "nothing"), to_string(TypedefAsExpression, "T"), to_string(InvalidOperands, "+"),
      to_string(InvalidOperands, "%"),         to_string(ExpectedExpression),       to_string(InvalidOperand, "~"),
      to_string(ExpectedRightParen),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid conditional and assignment expressions",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int re(int); float fv; const int cq = 1;\n"
                                      "int cb = (void)0 ? 1 : 2; int ca = 1 ? re : 2; int cc = 1 ? 2 3;\n"
                                      "int *rp; long *rl; int cf = 1 ? rp : rl;\n"
                                      "int an = 1 = 2; int ao = cq = 3; int ar = fv %= 2;\n"
                                      "struct S { int x; } s; struct U { int x; } u;\n"
                                      "int sa = sizeof(s = u); int sc = sizeof(1 ? s : u);\n"
                                      "struct C { const int x; } c; struct N { struct C c; } n;\n"
                                      "struct A { const int a[2]; } a; struct F; struct F *fp;\n"
                                      "int ma = sizeof(c = c); int mb = sizeof(n = n); int mc = sizeof(a = a);\n"
                                      "int md = sizeof(*fp = *fp); int me = sizeof(s = s);\n");
  // The parser keeps every object and function, even if its initializer is invalid.
  REQUIRE(unit.declarations.size() == 25);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(InvalidCondition), to_string(InvalidConditionalOperands),
      to_string(ExpectedColon),    to_string(InvalidConditionalOperands),
      to_string(NotAssignable),    to_string(NotAssignable),
      to_string(InvalidOperands, "%="),
      to_string(InvalidAssignment), to_string(InvalidConditionalOperands),
      to_string(NotAssignable),     to_string(NotAssignable),
      to_string(NotAssignable),     to_string(NotAssignable),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid increment expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "const int cq = 1; void *vp;\n"
                                      "int inc_const = ++cq; int dec_const = cq--; int inc_void = vp++;\n"
                                      "struct S; struct S *sp; int inc_incomplete = sizeof((*sp)++);\n"
                                      "struct C { const int x; } c; int inc_member = sizeof(++c);\n");
  // The parser keeps every object, even if its initializer is invalid.
  REQUIRE(unit.declarations.size() == 9);
  using enum ParseErrorCode;
  const std::array messages{to_string(NotAssignable), to_string(NotAssignable), to_string(InvalidOperand, "++"),
                            to_string(NotAssignable), to_string(NotAssignable)};
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid generic selections", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int dd = _Generic(1, default: 1, default: 2);\n"
                                      "int cc = _Generic(1, int: 1, signed int: 2);\n"
                                      "int ic = _Generic(1, void: 1, default: 2); int ia = _Generic(1, int[]: 1);\n"
                                      "int nf = _Generic(1, int(void): 1, default: 2);\n"
                                      "int nm = _Generic(1.5, int: 1); int mp = _Generic(1 int: 1);\n"
                                      "int mk = _Generic(1, int 1);\n");
  // The parser keeps each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 8);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(DuplicateDefaultAssociation), to_string(CompatibleAssociationTypes),
      to_string(IncompleteAssociationType),   to_string(IncompleteAssociationType),
      to_string(NonObjectAssociationType),    to_string(NoMatchingAssociation),
      to_string(ExpectedComma),               to_string(ExpectedColon),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser diagnoses invalid nullptr_t operands", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  // Reading n is not constant, although each of its three conversions is valid. No other type converts to nullptr_t,
  // and relational operators reject it.
  const auto unit = parse_source(ctx, "typeof(nullptr) n; int *q = n; _Bool bn = n; typeof(nullptr) o = n;\n"
                                      "typeof(nullptr) m = 0; int i = nullptr; int r = nullptr < 1;\n");
  // The parser keeps n and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 7);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(NotConstantInitializer), to_string(NotConstantInitializer), to_string(NotConstantInitializer),
      to_string(InvalidAssignment),      to_string(InvalidAssignment),      to_string(InvalidOperands, "<"),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser types nullptr_t comparisons, conditionals and casts",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "typeof(nullptr) n; int *p; int c;\n"
                        "unsigned z = sizeof(n == 0);\n"
                        "unsigned e = sizeof(0 != n && n == n && n == (void *)0 && (c ? p : nullptr) == nullptr);\n"
                        "unsigned cp = sizeof(c ? n : p), cn = sizeof(c ? nullptr : n);\n"
                        "unsigned cv = sizeof(c ? (void *)0 : n);\n"
                        "unsigned k = sizeof(((void)n, (_Bool)n, (typeof(n))nullptr)); int *q = (int *)nullptr;\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto &builtins = ctx.builtin_types();
  const auto operand = [&](std::string_view name) -> const Expression & {
    return sizeof_operand_of(find_declaration(ctx, unit, name));
  };
  // Comparing n with 0 leaves the 0 an int.
  CHECK(std::get<BinaryExpression>(operand("z").node).rhs->type.type == TypeRef{builtins.get(IntKind::Int)});
  CHECK(operand("cp").type.type == find_declaration(ctx, unit, "p").type.type);
  CHECK(operand("cn").type.type == TypeRef{builtins.get(BuiltinKind::NullPtr)});
  CHECK(operand("cv").type.type == TypeRef{ctx.types().pointer_to({builtins.get(BuiltinKind::Void), {}})});
}

TEST_CASE("C parser rejects nullptr_t comparisons, conditionals and casts",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "typeof(nullptr) n; int *p; int c;\n"
                    "unsigned a = sizeof(n == p); unsigned b = sizeof(n == 1); unsigned r = sizeof(n < n);\n"
                    "unsigned x = sizeof(c ? nullptr : 0); unsigned y = sizeof(c ? n : 0);\n"
                    "unsigned i = sizeof((int)n); unsigned z = sizeof((typeof(n))0);\n"
                    "unsigned w = sizeof((typeof(n))p);\n");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(InvalidOperands, "=="),       to_string(InvalidOperands, "=="),
      to_string(InvalidOperands, "<"),        to_string(InvalidConditionalOperands),
      to_string(InvalidConditionalOperands),  to_string(InvalidCast),
      to_string(InvalidCast),                 to_string(InvalidCast),
  };
  check_messages(ctx, messages);
}
