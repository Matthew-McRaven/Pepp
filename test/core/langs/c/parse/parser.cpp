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

#include <algorithm>
#include <array>
#include <bit>
#include <catch/catch.hpp>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>
#include "core/langs/c/lex/literal_encoding.hpp"
#include "core/langs/c/parse/constant_expression.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/string_run.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

TranslationUnit parse_source(CompileContext &ctx, std::string source) {
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", std::move(source)));
  return Parser(ctx, pp).parse_translation_unit();
}

// Returns the declaration with the name. The test fails if none exists.
const Declaration &find_declaration(CompileContext &ctx, const TranslationUnit &unit, std::string_view name) {
  const auto found = std::ranges::find_if(
      unit.declarations, [&](const Declaration &declaration) { return ctx.idents().text(declaration.name) == name; });
  REQUIRE(found != unit.declarations.end());
  return *found;
}

const Expression &initializer_of(const Declaration &declaration) {
  REQUIRE(declaration.initializer);
  return *declaration.initializer;
}

// Returns the operand of the 'sizeof' initializing the declaration, without the parentheses around it. A static
// initializer cannot read an object, but 'sizeof' does not evaluate its operand.
const Expression &sizeof_operand_of(const Declaration &declaration) {
  const auto &query = std::get<SizeQueryExpression>(initializer_of(declaration).node);
  REQUIRE(query.operand);
  return *std::get<ParenthesizedExpression>(query.operand->node).inner;
}

const Expression &unconverted(const Expression &expression) {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  return conversion ? *conversion->operand : expression;
}

// Returns the operand of an implicit conversion, or the expression itself.
const Expression &ignore_implicit_conversion(const Expression &expression) {
  const auto *conversion = std::get_if<Conversion>(&expression.node);
  return conversion && conversion->kind == ConversionKind::Implicit ? *conversion->operand : expression;
}

// Returns the comma expression inside a parenthesized expression, which may carry a conversion.
const CommaExpression &comma_in_parentheses(const Expression &expression) {
  const auto &group = std::get<ParenthesizedExpression>(unconverted(expression).node);
  return std::get<CommaExpression>(group.inner->node);
}

} // namespace

TEST_CASE("C parser retains declarations and macro sites", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(pep10());

  SECTION("empty input") {
    CHECK(parse_source(ctx, "").declarations.empty());
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("macro-expanded declaration") {
    const auto unit = parse_source(ctx, "#define DECL(n) int n;\nDECL(first)\nint second;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 2);
    ctx.reset_short();

    const auto &first = unit.declarations[0];
    const auto &second = unit.declarations[1];
    CHECK(ctx.idents().text(first.name) == "first");
    CHECK(ctx.idents().text(second.name) == "second");
    CHECK(first.name != second.name);
    CHECK(first.type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
    CHECK(second.type == first.type);

    const auto file = ctx.sources().find("main.c");
    REQUIRE(file);
    CHECK(first.type_site.location.file == file);
    CHECK(first.type_site.location.span.lower() == support::Location(0, 16));
    CHECK(first.name_site.location.file == file);
    CHECK(first.name_site.location.span.lower() == support::Location(1, 5));
    REQUIRE(first.type_site.expansion);
    REQUIRE(first.name_site.expansion);
    const auto &entry = ctx.locations().expansion(first.name_site.expansion);
    const auto *argument = std::get_if<ArgumentExpansion>(&entry);
    REQUIRE(argument);
    CHECK(ctx.idents().text(argument->parameter) == "n");
    CHECK(argument->parameter_site.span.lower() == support::Location(0, 20));
    CHECK(argument->parent == first.type_site.expansion);
    CHECK_FALSE(second.name_site.expansion);
  }
}

TEST_CASE("C parser applies specifiers to each declarator", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "static const unsigned long a, b;\nlong int const static unsigned c;\n"
                          "extern volatile long double d;\nchar (e); signed char ((f));\n"
                          "typedef const unsigned long Fixed;\n"
                          "typedef const unsigned long Fixed; volatile Fixed g;\n"
                          "int *x[3], (*p)[3], grid[2][3], *q, i, open[];\n"
                          "typedef int *Row[2]; const restrict Row row; void *volatile *v;\n"
                          "int fn(void), *get(), (*op[2])(void); typedef int F(void); F h;\n"
                          "int (*binary)(int, int), take(int a[4], void g(void), register const char *s),\n"
                          "    many(int (Fixed), int (*)[3], int[], ...),\n"
                          "    pick(int a[static 2], int b[const], int c[const restrict 3][4]);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 23);
    const auto &builtins = ctx.builtin_types();
    const auto unsigned_long = TypeRef{builtins.get(IntKind::ULong)};
    for (const auto &[index, name] : {std::pair{0uz, "a"}, std::pair{1uz, "b"}, std::pair{2uz, "c"}}) {
      const auto &object = unit.declarations[index];
      CHECK(ctx.idents().text(object.name) == name);
      CHECK(object.type.type == unsigned_long);
      CHECK(object.type.qualifiers.is_const);
      CHECK(object.storage == StorageClass::Static);
    }
    CHECK(unit.declarations[0].type_site.location == unit.declarations[1].type_site.location);
    CHECK(unit.declarations[0].name_site.location != unit.declarations[1].name_site.location);
    CHECK(unit.declarations[3].type.type == TypeRef{builtins.get(BuiltinKind::LongDouble)});
    CHECK(unit.declarations[3].type.qualifiers.is_volatile);
    CHECK(unit.declarations[3].storage == StorageClass::Extern);
    CHECK(unit.declarations[4].type.type == TypeRef{builtins.get(BuiltinKind::Char)});
    CHECK(ctx.idents().text(unit.declarations[5].name) == "f");
    CHECK(unit.declarations[5].type.type == TypeRef{builtins.get(IntKind::SChar)});
    CHECK(unit.declarations[6].type == QualifiedType{unsigned_long, {.is_const = true, .is_volatile = true}});

    auto &types = ctx.types();
    const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
      return QualifiedType{*types.array_of(element, count), {}};
    };
    const auto pointer_to = [&](QualifiedType pointee) { return QualifiedType{types.pointer_to(pointee), {}}; };
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    CHECK(unit.declarations[7].type == array_of(pointer_to(int_type), 3));
    CHECK(unit.declarations[8].type == pointer_to(array_of(int_type, 3)));
    CHECK(unit.declarations[9].type == array_of(array_of(int_type, 3), 2));
    CHECK(unit.declarations[10].type == pointer_to(int_type));
    CHECK(unit.declarations[11].type == int_type);
    CHECK(unit.declarations[12].type == array_of(int_type, std::nullopt));
    CHECK(unit.declarations[13].type ==
          array_of({pointer_to(int_type).type, {.is_const = true, .is_restrict = true}}, 2));
    const auto void_pointer = pointer_to({builtins.get(BuiltinKind::Void), {}});
    CHECK(unit.declarations[14].type == pointer_to({void_pointer.type, {.is_volatile = true}}));
    const auto function = [&](QualifiedType result, std::vector<TypeRef> parameters = {},
                              Prototype prototype = Prototype::Fixed) {
      return QualifiedType{*types.function_of(result, parameters, prototype), {}};
    };
    CHECK(unit.declarations[15].type == function(int_type));
    CHECK(unit.declarations[16].type == function(pointer_to(int_type)));
    CHECK(unit.declarations[17].type == array_of(pointer_to(function(int_type)), 2));
    CHECK(unit.declarations[18].type == function(int_type));
    CHECK(unit.declarations[19].type == pointer_to(function(int_type, {int_type.type, int_type.type})));
    CHECK(unit.declarations[19].parameters.empty());
    const auto char_pointer = pointer_to({builtins.get(BuiltinKind::Char), {.is_const = true}});
    const auto callback = pointer_to(function({builtins.get(BuiltinKind::Void), {}}));
    CHECK(unit.declarations[20].type ==
          function(int_type, {pointer_to(int_type).type, callback.type, char_pointer.type}));
    REQUIRE(unit.declarations[20].parameters.size() == 3);
    CHECK(unit.declarations[20].parameters[0].name == unit.declarations[0].name);
    const auto taker = pointer_to(function(int_type, {unsigned_long}));
    CHECK(unit.declarations[21].type ==
          function(int_type, {taker.type, pointer_to(array_of(int_type, 3)).type, pointer_to(int_type).type},
                   Prototype::Variadic));
    const auto rows = pointer_to(array_of(int_type, 4));
    CHECK(unit.declarations[22].type ==
          function(int_type, {pointer_to(int_type).type, pointer_to(int_type).type, rows.type}));
    const auto parameters = unit.declarations[22].parameters;
    REQUIRE(parameters.size() == 3);
    CHECK(parameters[0].type == pointer_to(int_type));
    CHECK(parameters[1].type == QualifiedType{pointer_to(int_type).type, {.is_const = true}});
    CHECK(parameters[2].type == QualifiedType{rows.type, {.is_const = true, .is_restrict = true}});
    CHECK_FALSE(unit.declarations[0].initializer);
  }
}

TEST_CASE("C parser types initializers and literals", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "int fn(void);\n"
                          "int one = 42, two = 1wb;\n"
                          "unsigned copy = sizeof(-one); int (*fp)(void) = fn;\n"
                          "int ch = 'a', c8 = u8'b', c16 = u'c', c32 = U'd', cw = L'e';\n"
                          "float fa = 1, fb = (float)1 + -(float)2, fc = ((float)1);\n"
                          "float fg = 1.5f; double dg = .5e1; long double lg = 0x1p-1L; int fi = 2.5 + 1;\n"
                          "int ci = (int)1.5, cj = ((int)2.5); int ck = (float)1.5;\n"
                          "int *z1 = 0, *z2 = (void *)0, *z3 = ((void *)(1 - 1)), *z4 = (void *)0L;\n"
                          "char *y1 = (char *)0; void *y2 = (void *)1, *y4 = (void *)(void *)0;\n"
                          "const void *y3 = (const void *)0;\n"
                          "unsigned wa = sizeof(1), wc = sizeof(0.0);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 30);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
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
    CHECK(std::get<IdentifierReference>(object.node).declaration.location == decl("one").name_site.location);
    CHECK(init("fp").category == ValueCategory::RValue);
    CHECK(init("fp").type == decl("fp").type);
    const auto &decayed = std::get<Conversion>(init("fp").node);
    CHECK(decayed.kind == ConversionKind::Decay);
    CHECK(decayed.operand->type == decl("fn").type);
    CHECK(decayed.operand->category == ValueCategory::FunctionDesignator);
    // A floating constant takes its type from its suffix. An integer object may be initialized by a floating constant
    // expression.
    const std::array<std::pair<std::string_view, BuiltinKind>, 3> reals{{
        {"fg", BuiltinKind::Float},
        {"dg", BuiltinKind::Double},
        {"lg", BuiltinKind::LongDouble},
    }};
    for (const auto &[name, kind] : reals) {
      CHECK(init(name).type == QualifiedType{builtins.get(kind), {}});
      CHECK(std::holds_alternative<FloatConstant>(init(name).node));
    }
    CHECK(unconverted(init("fi")).type.type == TypeRef{builtins.get(BuiltinKind::Double)});
    // Not null pointer constants: a qualified pointee, a nonzero value, a nested cast, and a floating zero.
    for (const auto *name : {"z1", "z2", "z3", "z4"})
      CHECK(is_null_pointer_constant(ignore_implicit_conversion(init(name))));
    for (const auto *name : {"y1", "y2", "y3", "y4"})
      CHECK_FALSE(is_null_pointer_constant(ignore_implicit_conversion(init(name))));
    for (const auto *name : {"wa", "wc"}) CHECK_FALSE(is_null_pointer_constant(sizeof_operand_of(decl(name))));
    // A character constant takes its type from its prefix.
    const std::array<std::pair<const BuiltinType *, u64>, 5> characters{{
        {builtins.get(IntKind::Int), 'a'},
        {builtins.char8_type(), 'b'},
        {builtins.char16_type(), 'c'},
        {builtins.char32_type(), 'd'},
        {builtins.wchar_type(), 'e'},
    }};
    const std::array names{"ch", "c8", "c16", "c32", "cw"};
    for (std::size_t i = 0; i < characters.size(); ++i) {
      CHECK(unconverted(init(names[i])).type.type == TypeRef{characters[i].first});
      CHECK(std::get<IntegerConstant>(unconverted(init(names[i])).node).value == characters[i].second);
    }
  }
}

TEST_CASE("C parser types binary and unary expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "int one = 42; short sh; const int cn = 4;\n"
                          "int sum = 1 + 2 * 3, diff = 8 - 3 - 2, cmp = 1u < 2L, shl = 1 << 2L; long wide = 1 + 2L;\n"
                          "unsigned rd = sizeof(cn + 1);\n"
                          "int neg = -1, flip = ~1u, nt = !2L, grp = (1 + 2) * 3, mix = -1 + 2;\n"
                          "unsigned pv = sizeof((one)), pr = sizeof(-sh);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 16);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto init = [&](std::string_view name) -> const Expression & {
      return initializer_of(find_declaration(ctx, unit, name));
    };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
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
    const auto &read = *std::get<BinaryExpression>(sizeof_operand("rd").node).lhs;
    CHECK(read.type == int_type);
    CHECK(read.category == ValueCategory::RValue);
    CHECK(unconverted(read).type.qualifiers.is_const);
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

TEST_CASE("C parser types conditional, assignment, and comma expressions",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "int one = 42; short sh;\n"
                          "int cd = 1 ? 2 : 3, ce = 0 ? 1 : 2L, cr = 1 ? 2 : 3 ? 4 : 5, cm = 1 ? 2 ? 3 : 4 : 5;\n"
                          "unsigned at = sizeof(one = 2), au = sizeof(one += 3 * 2), av = sizeof(sh <<= 1L);\n"
                          "unsigned aw = sizeof(one = sh = 3), ax = sizeof(sh += 5L);\n"
                          "unsigned ka = sizeof((1, 2L)), kb = sizeof((one, sh, 3)), kc = sizeof((1, one));\n"
                          "unsigned kd = sizeof(1 ? 2, 3L : 4);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 15);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto init = [&](std::string_view name) -> const Expression & { return initializer_of(decl(name)); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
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
    // A comma yields an rvalue of its right operand's type after lvalue conversion and decay, and a chain groups to the
    // left. A comma is also valid inside parentheses and as the middle operand of '?:'.
    CHECK(sizeof_operand("ka").type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(sizeof_operand("ka").category == ValueCategory::RValue);
    CHECK(std::holds_alternative<CommaExpression>(comma_in_parentheses(sizeof_operand("kb")).lhs->node));
    CHECK(std::holds_alternative<IdentifierReference>(
        std::get<CommaExpression>(comma_in_parentheses(sizeof_operand("kb")).lhs->node).lhs->node));
    CHECK(std::holds_alternative<Conversion>(comma_in_parentheses(sizeof_operand("kc")).rhs->node));
    CHECK(std::holds_alternative<CommaExpression>(conditional_in(sizeof_operand("kd")).when_true->node));
  }
}

TEST_CASE("C parser types size queries, conversions, and address operators",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int *x[3], mat[3]; typedef int *Row[2]; const restrict Row row;\n"
                                        "int fn(void), one = 42; short sh; void *volatile *v;\n"
                                        "unsigned sq = sizeof(int (*)[3]), sr = sizeof row, ss = alignof(long);\n"
                                        "unsigned st = sizeof(Row) * 2, su = sizeof (one) + 1;\n"
                                        "int **da = x; unsigned dc = sizeof((1, x)), dd = sizeof((1, fn));\n"
                                        "unsigned ya = sizeof((const long)one + 1); long yb = (unsigned char)300;\n"
                                        "unsigned yc = sizeof((int)(short)-sh), yd = sizeof(((void)one, 2));\n"
                                        "unsigned ye = sizeof((one ? (void)0 : (void)1, 2));\n"
                                        "int *pa = &one, **pb = &pa, (*pd)(void) = &fn, (*pe)(void) = *fn;\n"
                                        "unsigned pc = sizeof(*pa), pg = sizeof(**x + 1), ph = sizeof((**v, 2));\n"
                                        "int (*pf)[3] = &*&mat; unsigned vq = sizeof(&**v);\n"
                                        "int *pn = 0, *pq = &(one), *pw = (&one);\n"
                                        "const void *pz = &one; int *py = (void *)&one;\n"
                                        "unsigned ad = sizeof(mat + 1), ag = sizeof(*(x + 1));\n"
                                        "unsigned ai = sizeof(pa -= sh), ak = sizeof(mat - mat);\n"
                                        "unsigned sa = sizeof(mat[1]), sb = sizeof(1[mat]), sc = sizeof(x[1][2]);\n"
                                        "unsigned sd = sizeof(&mat[1]), ce = sizeof((long)mat);\n"
                                        "unsigned cf = sizeof((char *)one); int *cg = (int *)1;\n"
                                        "unsigned ea = sizeof(pa == 0), eb = sizeof(0 == pa), ed = sizeof(!pa);\n"
                                        "unsigned ef = sizeof(mat ? 1 : 2);\n"
                                        "unsigned eg = sizeof(pd == (void *)0);\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 50);
    const auto &builtins = ctx.builtin_types();
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const auto decl = [&](std::string_view name) -> const Declaration & { return find_declaration(ctx, unit, name); };
    const auto init = [&](std::string_view name) -> const Expression & { return initializer_of(decl(name)); };
    const auto sizeof_operand = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(decl(name));
    };
    // A size query is a size_t rvalue. 'sizeof' gives an array operand the size of the whole array, and accepts a
    // parenthesized type name or expression.
    const auto query_of = [&](const Expression &expression) -> const SizeQueryExpression & {
      return std::get<SizeQueryExpression>(expression.node);
    };
    CHECK(init("sq").type == QualifiedType{builtins.size_type(), {}});
    CHECK(query_of(init("sq")).value == layout.ptr_t.size);
    CHECK(query_of(init("sr")).value == 2u * layout.ptr_t.size);
    CHECK(query_of(init("ss")).value == layout.long_t.align);
    CHECK(query_of(init("ss")).kind == SizeQueryKind::Alignof);
    CHECK_FALSE(query_of(init("sq")).operand);
    CHECK(query_of(init("sr")).operand);
    CHECK(query_of(*std::get<BinaryExpression>(init("st").node).lhs).value == 2u * layout.ptr_t.size);
    CHECK(query_of(*std::get<BinaryExpression>(init("su").node).lhs).value == layout.int_t.size);
    // An array or function decays to an rvalue pointer in an initializer and in the right operand of a comma.
    const auto decay_of = [&](const Expression &decayed, std::string_view name) -> const Conversion & {
      CHECK(decayed.category == ValueCategory::RValue);
      CHECK(decayed.type == decl(name).type);
      return std::get<Conversion>(decayed.node);
    };
    const auto &array_decay = decay_of(init("da"), "da");
    CHECK(array_decay.kind == ConversionKind::Decay);
    CHECK(array_decay.operand->category == ValueCategory::LValue);
    CHECK(decay_of(*comma_in_parentheses(sizeof_operand("dc")).rhs, "da").kind == ConversionKind::Decay);
    CHECK(decay_of(*comma_in_parentheses(sizeof_operand("dd")).rhs, "pd").kind == ConversionKind::Decay);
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
    const auto &narrowed = cast_of(unconverted(init("yb")), builtins.get(IntKind::UChar));
    CHECK(std::get<IntegerConstant>(narrowed.operand->node).value == 300);
    const auto &outer = cast_of(sizeof_operand("yc"), int_type.type);
    cast_of(*outer.operand, builtins.get(IntKind::Short));
    cast_of(*comma_in_parentheses(sizeof_operand("yd")).lhs, builtins.get(BuiltinKind::Void));
    CHECK(comma_in_parentheses(sizeof_operand("ye")).lhs->type == QualifiedType{builtins.get(BuiltinKind::Void), {}});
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
    // Pointer arithmetic decays an array operand and yields the pointer type, as does a compound assignment on a
    // pointer.
    const QualifiedType int_pointer{ctx.types().pointer_to(int_type), {}};
    CHECK(sizeof_operand("ad").type == int_pointer);
    CHECK(std::get<Conversion>(std::get<BinaryExpression>(sizeof_operand("ad").node).lhs->node).kind ==
          ConversionKind::Decay);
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
    // An array operand decays before the cast. An integer constant cast to a pointer type is an address constant (C23
    // 6.6p11).
    CHECK(sizeof_operand("ce").type.type == TypeRef{builtins.get(IntKind::Long)});
    CHECK(std::get<Conversion>(std::get<Conversion>(sizeof_operand("ce").node).operand->node).kind ==
          ConversionKind::Decay);
    CHECK(sizeof_operand("cf").type ==
          QualifiedType{ctx.types().pointer_to({builtins.get(BuiltinKind::Char), {}}), {}});
    CHECK(decl("cg").initializer);
    CHECK(sizeof_operand("sc").type == int_type);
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
    // A pointer initializer converts to the type of its object.
    CHECK(init("pz").type == decl("pz").type);
    CHECK(init("py").type == decl("py").type);
    CHECK(std::get<AddressOfExpression>(sizeof_operand("sd").node).operand->type == int_type);
    CHECK(sizeof_operand("ak").type == QualifiedType{builtins.ptrdiff_type(), {}});
    CHECK(std::get<Conversion>(std::get<BinaryExpression>(sizeof_operand("ak").node).rhs->node).kind ==
          ConversionKind::Decay);
    CHECK(sizeof_operand("ag").type == int_pointer);
    CHECK(sizeof_operand("ag").category == ValueCategory::LValue);
    CHECK(std::get<AssignmentExpression>(sizeof_operand("ai").node).computation_result == decl("pa").type.type);
  }
}

TEST_CASE("C parser sizes arrays from constant expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(
        ctx, "char ba[1 + 2 * 3], bb[(3 > 2) && (0 || 5)], bc[1 ? 2 : 1 / 0], bd[1 || 1 / 0], be[-1u > 0];\n"
             "char bf[(unsigned char)300], bg[sizeof(long) * 2], bh[7 % 3 << 1], bi[~0u >> 4], bj[5 > 3 ? 10 : 20];\n"
             "char bm[1 + (0 && 1 / 0)], bn[1 + (1uwb + 1uwb)], bk[2][3][2 * 2];\n"
             "char bp[(int)2.9 + 1], bq[(int)(2.9)];\n");
    REQUIRE_FALSE(ctx.has_errors());
    // A conditional skips its unselected arm, and '&&' and '||' skip their right operand once the left decides, because
    // evaluating any of them would divide by zero. A bit-precise sum wraps at its own width. A cast truncates a
    // floating constant, even inside parentheses.
    const std::array<std::pair<std::string_view, u64>, 14> counts{{
        {"ba", 7},
        {"bb", 1},
        {"bc", 2},
        {"bd", 1},
        {"be", 1},
        {"bf", 44},
        {"bg", 2u * layout.long_t.size},
        {"bh", 2},
        {"bi", bits::mask(layout.int_t.size) >> 4},
        {"bj", 10},
        {"bm", 1},
        {"bn", 1},
        {"bp", 3},
        {"bq", 2},
    }};
    for (const auto &[name, count] : counts) {
      const auto type = find_declaration(ctx, unit, name).type.type;
      CHECK(std::get<const ArrayType *>(type)->count == count);
    }
    const auto *outer = std::get<const ArrayType *>(find_declaration(ctx, unit, "bk").type.type);
    const auto *middle = std::get<const ArrayType *>(outer->element.type);
    const auto *inner = std::get<const ArrayType *>(middle->element.type);
    CHECK(outer->count == 2);
    CHECK(middle->count == 3);
    CHECK(inner->count == 4);
  }
}

TEST_CASE("C parser joins adjacent string literals", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  using namespace std::string_literals;
  using namespace std::string_view_literals;
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, R"(#define PRE "x"
unsigned a = sizeof("a" "b"), b = sizeof(PRE "y\0" "z"), c = sizeof("a" L"b" "c"), d = sizeof(u8"" u8"q");
const char *p = "p" "q";
)");
    REQUIRE_FALSE(ctx.has_errors());
    // A reset arena reuses its first chunk, so overwrite that chunk to expose any dangling view.
    ctx.reset_short();
    for (int i = 0; i < 16; ++i) std::memset(ctx.short_arena().allocate(512, 8), 0xAA, 512);

    const auto &builtins = ctx.builtin_types();
    const auto literal = [&](std::string_view name) -> const Expression & {
      return sizeof_operand_of(find_declaration(ctx, unit, name));
    };
    // Each unit of a wide literal has the width of wchar_t, with the character in its least significant byte.
    const auto wide = [&](std::string_view text) {
      const std::string padding(layout.int_spec(layout.wchar_type).size - 1u, '\0');
      std::string bytes;
      for (const char c : text) bytes += layout.byte_order == std::endian::big ? padding + c : c + padding;
      return bytes;
    };
    const std::array<std::tuple<std::string_view, std::string, LiteralEncoding>, 4> expected{{
        {"a", "ab\0"s, LiteralEncoding::None},
        {"b", "xy\0z\0"s, LiteralEncoding::None},
        {"c", wide("abc\0"sv), LiteralEncoding::Wide},
        {"d", "q\0"s, LiteralEncoding::Utf8},
    }};
    for (const auto &[name, bytes, encoding] : expected) {
      CAPTURE(name);
      const auto &string = literal(name);
      CHECK(std::get<StringLiteral>(string.node).bytes == bytes);
      CHECK(string.category == ValueCategory::LValue);
      const auto *array = std::get<const ArrayType *>(string.type.type);
      CHECK(array->element == QualifiedType{code_unit_type(encoding, builtins), {}});
      CHECK(array->count == bytes.size() / code_unit_size(encoding, layout));
      const auto &query = std::get<SizeQueryExpression>(initializer_of(find_declaration(ctx, unit, name)).node);
      CHECK(query.value == bytes.size());
    }
    // A string literal has a constant address, so it may initialize a pointer. The initializer decays, then adds const.
    const auto &decayed = unconverted(initializer_of(find_declaration(ctx, unit, "p")));
    CHECK(std::get<StringLiteral>(unconverted(decayed).node).bytes == "pq\0"sv);
  }

  SECTION("mixed prefixes and a literal the joined prefix cannot encode are rejected") {
    CompileContext ctx(pep10());
    parse_source(ctx, "unsigned a = sizeof(u\"a\" U\"b\"); unsigned b = sizeof(\"\xC2\" L\"c\");\n");
    using enum ParseErrorCode;
    const std::array messages{to_string(MixedStringPrefixes), to_string(UnconvertibleString)};
    REQUIRE(ctx.diagnostics().count() == messages.size());
    auto diagnostic = ctx.diagnostics().begin();
    for (const auto &message : messages) CHECK((diagnostic++)->second.message == message);
  }
}

TEST_CASE("C parser checks static assertions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit =
        parse_source(ctx, "_Static_assert(sizeof(long) == 4, \"long is four\"); static_assert(1 || 1 / 0);\n"
                          "_Static_assert(sizeof(int) == 4, \"int is four\");\n"
                          "static_assert(sizeof(int) == 2); static_assert(0, \"a\" \"b\"); int after;\n"
                          "static_assert(after, \"x\"); static_assert(1, 2); static_assert 1;\n"
                          "static_assert(1 / 0, \"d\"); static_assert(1, \"ok\"); int tail;\n"
                          "static_assert((int)1.5 == 1);\n");
    // An assertion declares nothing, and recovery after a failed one consumes its ';'.
    CHECK(unit.declarations.size() == 2);
    // Each int size fails a different assertion, the second on Pep/10 and the first of the third line on RV32. The
    // diagnostic quotes the adjacent literals as written, joined by single spaces.
    using enum ParseErrorCode;
    const bool is_pep10 = layout.arch == pep10().arch;
    const std::array messages{
        is_pep10 ? to_string(StaticAssertFailed, "\"int is four\"") : to_string(StaticAssertFailed),
        to_string(StaticAssertFailed, "\"a\" \"b\""),
        to_string(NotConstant),
        to_string(ExpectedStringLiteral),
        to_string(ExpectedLeftParen),
        to_string(ConstantDivisionByZero),
    };
    REQUIRE(ctx.diagnostics().count() == messages.size());
    auto diagnostic = ctx.diagnostics().begin();
    for (const auto &message : messages) CHECK((diagnostic++)->second.message == message);
  }
}

TEST_CASE("C parser reads bit-precise integer types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10(), rv32()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "_BitInt(3) ba, *bb; unsigned _BitInt(sizeof(long) * 8) bc;\n"
                                        "const _BitInt(5) signed bd; _BitInt(2) unsigned be; typedef _BitInt(7) Word;\n"
                                        "Word bf; _BitInt(7) bg; unsigned bh = sizeof(_BitInt(9));\n"
                                        "int one; _BitInt(-1) ec;\n"
                                        "_BitInt(65536) ed; _BitInt 3 ee; _BitInt(3) int ef; _BitInt(one) eg;\n"
                                        "char wide[(_BitInt(100))3]; _BitInt(3) unsigned tail;\n");
    const auto bit_int = [&](u16 width, bool is_unsigned) {
      return TypeRef{ctx.builtin_types().get(BitIntType{width, is_unsigned})};
    };
    const auto type_of = [&](std::string_view name) { return find_declaration(ctx, unit, name).type.type; };
    CHECK(type_of("ba") == bit_int(3, false));
    CHECK(type_of("bc") == bit_int(8u * layout.long_t.size, true));
    CHECK(type_of("bd") == bit_int(5, false));
    CHECK(find_declaration(ctx, unit, "bd").type.qualifiers.is_const);
    CHECK(type_of("be") == bit_int(2, true));
    // Equal widths and signedness give one type, whether written through a typedef or as a second _BitInt(7).
    CHECK(type_of("bf") == bit_int(7, false));
    CHECK(type_of("bf") == type_of("bg"));
    CHECK(type_of("tail") == bit_int(3, true));
    CHECK(std::get<const PointerType *>(type_of("bb"))->pointee.type == bit_int(3, false));
    // A type name reads the same specifier. A 9-bit type occupies 2 bytes.
    const auto &size = unconverted(initializer_of(find_declaration(ctx, unit, "bh")));
    CHECK(std::get<SizeQueryExpression>(size.node).value == 2);
    // The width must be a constant in range, and only signed or unsigned combines with _BitInt. The evaluator rejects
    // an array bound cast to _BitInt(100) as wider than 64 bits.
    using enum ParseErrorCode;
    const std::array messages{
        to_string(BitIntWidthTooSmall), to_string(BitIntWidthTooLarge), to_string(ExpectedLeftParen),
        to_string(ConflictingTypes),    to_string(NotConstant),         to_string(ConstantTooWide),
    };
    REQUIRE(ctx.diagnostics().count() == messages.size());
    auto diagnostic = ctx.diagnostics().begin();
    for (const auto &message : messages) CHECK((diagnostic++)->second.message == message);
  }
}

TEST_CASE("C parser diagnoses invalid declarations and resumes", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  const auto unit = parse_source(
      ctx,
      "short float bad; static extern int lost; int partial, ; inline int alias;\n"
      "int missing\nconst unsigned good;\n"
      "typedef void V; typedef int T; typedef long T; T int y;\n"
      "typedef int \\u00e9t; int \\u00e9t;\n"
      "int f[n]; int (*p int a[3][] int b[2 int *_Atomic const q;\n"
      "void v[2]; int z[0]; int h[1.5];\n"
      "int w[2](void); int x()[3]; int (*restrict r)(void);\n"
      "typedef int F(void); const F k;\n"
      "void d(int x, int x); void m(int, void); register int n; void s(static int);\n"
      "int o[static 3]; void pa(int a[2][const 3]); void pb(int (*a)[static 3]);\n"
      "void pc(int a[static]);\n"
      "extern int ra[]; int ra[3]; int ra[4]; int re(int); int re(long); int rg(); int rg(int);\n"
      "static int la; int la; int lb; static int lb; static int lc; extern int lc;\n"
      "static int ld(); int ld();\n"
      "typedef int Ti = 2; void fi(void) = 3; int ai[2] = 1;\n"
      "int qa, qb qc; unsigned use = sizeof qa; int ua = nothing; int ub = T;\n"
      "int io = re + 1; float fv; int fm = fv % 2; int ts = 1 +;\n"
      "float fq; int ni = ~fq; int mp = (1 + 2;\n"
      "int cb = (void)0 ? 1 : 2; int ca = 1 ? re : 2; int cc = 1 ? 2 3;\n"
      "int an = 1 = 2; const int cq = 1; int ao = cq = 3; int ar = fv %= 2;\n"
      "int sv = sizeof(void); int sw = sizeof(int x); int sy = sizeof(static int);\n"
      "int sz = alignof 4; char huge[4294967296]; int yz = (int)(void)1;\n"
      "int ph = &1; int pi = *1;\n"
      "int nz = qa; int dz = 1 / 0; int *nr = &qa; int *ns = nr; float fy = fv + 1;\n"
      "int *nt = &*nr; int *ib = 1; char *ic = nr; int ig = (qa = nr);\n"
      "int *nv = nr + nr; int sx = qa[1]; int sy = nr[1; int tz = nr == 1;\n"
      "int zq[1 - 1]; int ng[-1]; int nc[qa]; char tl[4294967296][1 / 0];\n"
      "int fc[1 << 40]; int fd[(int)(~0u >> 1) + 1];\n"
      "int ga[1 ? qa : 2]; int gb[(1, 2)]; int gc[1wb + 1wb];\n"
      "int nf[(int)(1.5 + 1)]; int ov = (int)1e10;\n"
      "int fs = 1.5x; double fo = 1e999; int fe = 1.5e+; int big = 99999999999999999999; int tail =");
  // partial and missing (each read before its error), good, each valid redeclaration and linkage case, then the
  // objects with a failed initializer, each valid object between them, and use.
  REQUIRE(unit.declarations.size() == 60);
  CHECK(ctx.idents().text(unit.declarations[0].name) == "partial");
  CHECK(ctx.idents().text(unit.declarations[1].name) == "missing");
  const auto &good = unit.declarations[2];
  CHECK(ctx.idents().text(good.name) == "good");
  CHECK(good.type.type == TypeRef{ctx.builtin_types().get(IntKind::UInt)});
  CHECK(good.type.qualifiers.is_const);
  using enum ParseErrorCode;
  const auto redeclared = [](std::string_view name) { return to_string(IncompatibleRedeclaration, name); };
  // Messages that quote an identifier, a number, an operator, or a keyword use the text as written.
  // clang-format off
  const std::array messages{
      to_string(ConflictingTypes),     to_string(ConflictingStorage),         to_string(ExpectedName),
      to_string(UnsupportedSpecifier), to_string(ExpectedSemicolon),          to_string(ConflictingTypedef, "T"),
      to_string(ConflictingTypes),     to_string(RedeclaredKind, "\\u00e9t"), to_string(UnknownIdentifier, "n"),
      to_string(ExpectedRightParen),   to_string(IncompleteElement),          to_string(ExpectedRightBracket),
      to_string(UnsupportedSpecifier), to_string(IncompleteElement),          to_string(InvalidArrayBound),
      to_string(NotConstant),          to_string(FunctionElement),            to_string(InvalidReturnType),
      to_string(RestrictedObject),     to_string(QualifiedFunction),          to_string(DuplicateParameter, "x"),
      to_string(VoidParameter),        to_string(FileScopeRegister),          to_string(ParameterStorage),
      to_string(MisplacedBracketKeyword), to_string(MisplacedBracketKeyword), to_string(MisplacedBracketKeyword),
      to_string(StaticWithoutBound),   redeclared("ra"),                      redeclared("re"),
      redeclared("rg"),                to_string(ConflictingLinkage, "la"),   to_string(ConflictingLinkage, "lb"),
      to_string(NotInitializable),     to_string(NotInitializable),           to_string(UnsupportedInitializer),
      to_string(ExpectedSemicolon),    to_string(UnknownIdentifier, "nothing"), to_string(TypedefAsExpression, "T"),
      to_string(InvalidOperands, "+"), to_string(InvalidOperands, "%"),       to_string(ExpectedExpression),
      to_string(InvalidOperand, "~"),  to_string(ExpectedRightParen),
      to_string(InvalidCondition),     to_string(InvalidConditionalOperands), to_string(ExpectedColon),
      to_string(NotAssignable),        to_string(NotAssignable),              to_string(InvalidOperands, "%="),
      to_string(InvalidSizeOperand, "sizeof"),
      to_string(NameInTypeName, "x"),  to_string(StorageInTypeName),          to_string(ExpectedTypeName),
      to_string(ArrayTooLarge),        to_string(InvalidCast),                to_string(InvalidOperand, "&"),
      to_string(InvalidOperand, "*"),  to_string(NotConstantInitializer),     to_string(ConstantDivisionByZero),
      to_string(NotConstantInitializer), to_string(NotConstantInitializer),   to_string(NotConstantInitializer),
      to_string(InvalidAssignment),    to_string(InvalidAssignment),          to_string(InvalidAssignment),
      to_string(InvalidOperands, "+"),    to_string(InvalidOperands, "["),       to_string(ExpectedRightBracket),
      to_string(InvalidOperands, "=="),
      to_string(InvalidArrayBound),    to_string(InvalidArrayBound),
      to_string(NotConstant),          to_string(ConstantDivisionByZero),     to_string(ConstantShiftOutOfRange),
      to_string(ConstantOverflow),     to_string(NotConstant),                to_string(NotConstant),
      to_string(ConstantOverflow),     to_string(NotConstant),                to_string(ConstantOverflow),
      to_string(InvalidFloatSuffix, "x"),
      to_string(FloatOutOfRange, "1e999"), to_string(InvalidNumber, "1.5e+"),
      to_string(InvalidNumber, "99999999999999999999"),
      to_string(ExpectedExpression)};
  // clang-format on
  REQUIRE(ctx.diagnostics().count() == messages.size());
  auto diagnostic = ctx.diagnostics().begin();
  CHECK(diagnostic->first.span.lower() == support::Location(0, 6));
  for (const auto &message : messages) CHECK((diagnostic++)->second.message == message);
  // The diagnostic for an invalid suffix covers only the suffix.
  const auto suffix = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == to_string(InvalidFloatSuffix, "x"); });
  REQUIRE(suffix != ctx.diagnostics().end());
  CHECK(suffix->first.span.upper().column - suffix->first.span.lower().column == 1);
  // A name declared before an error stays in scope, so `qa` resolves in a later initializer.
  const auto &use = unit.declarations[17].initializer;
  REQUIRE(use);
  const auto &read = *std::get<SizeQueryExpression>(use->node).operand;
  CHECK(std::get<IdentifierReference>(read.node).name == unit.declarations[15].name);
  // The note points at the latest earlier declaration.
  const auto conflict = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == redeclared("ra"); });
  REQUIRE(conflict != ctx.diagnostics().end());
  REQUIRE(conflict->second.notes.size() == 1);
  CHECK(conflict->second.notes.front().message == "previous declaration of 'ra' is here");
  CHECK(conflict->second.notes.front().where.span.lower() == support::Location(12, 21));
}

TEST_CASE("C parser checks scalar declaration constraints in the selected standard",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  SECTION("C89 permits an omitted type and rejects long long and bracket keywords") {
    CompileOptions options;
    options.std = CStd::C89;
    CompileContext ctx(pep10(), options);
    const auto unit =
        parse_source(ctx, "static legacy; long long later; long double long conflict; int bad[static 2];");
    REQUIRE(unit.declarations.size() == 1);
    CHECK(unit.declarations.front().type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
    CHECK(unit.declarations.front().storage == StorageClass::Static);
    REQUIRE(ctx.diagnostics().count() == 3);
    auto diagnostic = ctx.diagnostics().begin();
    CHECK(diagnostic->second.message == to_string(ParseErrorCode::LongLongRequiresC99));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::ConflictingTypes));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::BracketKeywordRequiresC99));
  }
  SECTION("C99 rejects an omitted type, a restrict int, a void object and a repeated typedef") {
    CompileOptions options;
    options.std = CStd::C99;
    CompileContext ctx(rv32(), options);
    const auto unit = parse_source(
        ctx,
        "static legacy; int restrict bad; void nothing; long signed long int good;"
        "typedef int T; typedef int T; int old(), none(void); void dots(...);"
        "extern const int arr[]; const int arr[2]; int part(); int part(int); _Static_assert(1); _BitInt(3) wide;");
    REQUIRE(unit.declarations.size() == 7);
    CHECK(std::get<const FunctionType *>(unit.declarations[1].type.type)->prototype == Prototype::None);
    CHECK(std::get<const FunctionType *>(unit.declarations[2].type.type)->prototype == Prototype::Fixed);
    CHECK(unit.declarations.front().type.type == TypeRef{ctx.builtin_types().get(IntKind::LLong)});
    REQUIRE(ctx.diagnostics().count() == 7);
    auto diagnostic = ctx.diagnostics().begin();
    CHECK(diagnostic->second.message == to_string(ParseErrorCode::ExpectedType));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::RestrictedObject));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::VoidObject));
    CHECK(diagnostic->first.span.lower() == support::Location(0, 38));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::TypedefRedefinitionRequiresC11, "T"));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::ExpectedSpecifier));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::StaticAssertMessageRequiresC23));
    CHECK((++diagnostic)->second.message == to_string(ParseErrorCode::BitIntRequiresC23));
  }
}

TEST_CASE("C parser yields pending declarators before pulling more input",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", "unsigned a, b;\n#include \"missing.h\"\n"));
  Parser parser(ctx, pp);
  const auto a = parser.next_declaration();
  REQUIRE(a);
  CHECK(ctx.idents().text(a->name) == "a");
  const auto b = parser.next_declaration();
  REQUIRE(b);
  CHECK(ctx.idents().text(b->name) == "b");
  CHECK_FALSE(ctx.has_errors());
  CHECK_FALSE(parser.next_declaration());
  CHECK(ctx.diagnostics().count() == 1);
}

TEST_CASE("C declaration parsing pulls preprocessing input on demand",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", "int first;\n#include \"missing.h\"\nint second;\n"));
  Parser parser(ctx, pp);

  const auto first = parser.next_declaration();
  REQUIRE(first);
  CHECK(ctx.idents().text(first->name) == "first");
  CHECK(ctx.diagnostics().count() == 0);

  const auto rest = parser.parse_translation_unit();
  REQUIRE(rest.declarations.size() == 1);
  CHECK(ctx.idents().text(rest.declarations.front().name) == "second");
  REQUIRE(ctx.diagnostics().count() == 1);
  CHECK(ctx.diagnostics().begin()->second.message == to_string(PPUnaryError::HeaderNotFound, "missing.h"));
}

TEST_CASE("C preprocessor counter output survives token buffer rollback",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", "__COUNTER__ __COUNTER__"));
  lex::TokenBuffer<Token, Preprocessor> tokens(pp);

  {
    lex::TokenBuffer<Token, Preprocessor>::Savepoint savepoint(tokens);
    CHECK(tokens.advance().text == "0");
    savepoint.rollback();
  }

  CHECK(tokens.advance().text == "0");
  CHECK(tokens.advance().text == "1");
  CHECK(tokens.peek().is_eof());
  CHECK_FALSE(ctx.has_errors());
}

TEST_CASE("C parser reports missing syntax after the last token", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  const auto unit = parse_source(ctx, "#define DECL(n) int n\nDECL(value)\n");
  REQUIRE(unit.declarations.size() == 1);
  CHECK(ctx.idents().text(unit.declarations.front().name) == "value");
  REQUIRE(ctx.diagnostics().count() == 1);
  const auto &[site, diagnostic] = *ctx.diagnostics().begin();
  const auto file = ctx.sources().find("main.c");
  CHECK(diagnostic.message == "expected ';' after declaration");
  CHECK(site.file == file);
  CHECK(site.span.lower() == support::Location(1, 10));
  CHECK(site.span.upper() == site.span.lower());
  REQUIRE(diagnostic.notes.size() == 2);
  CHECK(diagnostic.notes[0].where.file == file);
  CHECK(diagnostic.notes[0].where.span.lower() == support::Location(0, 20));
  CHECK(diagnostic.notes[1].where.span.lower() == support::Location(1, 0));
}

TEST_CASE("C parser reports a malformed declaration once and resumes",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  std::string input;
  std::string expected_message;
  std::optional<u32> invocation_row;
  // The declarator `lost` is declared before an error in six sections.
  std::size_t expected_count = 1;

  SECTION("missing identifier before semicolon") {
    input = "int (*; int good;";
    expected_message = "expected identifier in declaration";
  }
  SECTION("keyword cannot name an object") {
    input = "int while; int good;";
    expected_message = "expected identifier in declaration";
  }
  SECTION("nested semicolon and int do not restart an external declaration") {
    input = "int (int hidden;); int good;";
    expected_message = to_string(ParseErrorCode::ExpectedName);
  }
  SECTION("unclosed parenthesis does not hide the next declaration") {
    input = "int (int lost;\nint good;";
    expected_message = to_string(ParseErrorCode::ExpectedName);
  }
  SECTION("missing closer is skipped once with its parenthesis") {
    input = "int (*lost int x); int good;";
    expected_message = to_string(ParseErrorCode::ExpectedRightParen);
  }
  SECTION("missing semicolon before the next declaration") {
    input = "int lost int good;";
    expected_count = 2;
    expected_message = "expected ';' after declaration";
  }
  SECTION("missing semicolon before a typedef name") {
    input = "typedef int T; int lost T good;";
    expected_count = 2;
    expected_message = to_string(ParseErrorCode::ExpectedSemicolon);
  }
  SECTION("qualifier and typedef name after '*' do not restart a declaration") {
    input = "typedef int T; int lost *const T; int good;";
    expected_count = 2;
    expected_message = to_string(ParseErrorCode::ExpectedSemicolon);
  }
  SECTION("typedef name is in scope before its semicolon") {
    input = "typedef int T, ; T good;";
    expected_message = to_string(ParseErrorCode::ExpectedName);
  }
  SECTION("number substituted for a name") {
    input = "#define DECL(n) int n;\nDECL(123)\nint good;\n";
    expected_message = "expected identifier in declaration";
    invocation_row = 1;
  }
  SECTION("invalid token substituted for a name") {
    input = "#define DECL(n) int n;\nDECL(@)\nint good;\n";
    expected_message = to_string(PPUnaryError::StrayCharacter, "@");
    invocation_row = 1;
  }
  SECTION("preprocessing already diagnosed the token") {
    input = "int _Pragma; int good;";
    expected_message = to_string(PPNullaryError::PragmaOperand);
  }
  SECTION("missing expression leaves the semicolon for recovery") {
    input = "int lost = ; int good;";
    expected_message = to_string(ParseErrorCode::ExpectedExpression);
    expected_count = 2;
  }
  SECTION("keyword in place of an expression") {
    input = "int lost = while; int good;";
    expected_message = to_string(ParseErrorCode::ExpectedExpression);
    expected_count = 2;
  }
  SECTION("preprocessing already diagnosed the expression token") {
    input = "int lost = _Pragma; int good;";
    expected_message = to_string(PPNullaryError::PragmaOperand);
    expected_count = 2;
  }
  SECTION("failed token paste keeps its diagnostic through rescan") {
    input = "#define DECL(n) int n ## +;\n#define NAME 123\nDECL(NAME)\nint good;\n";
    expected_message = to_string(PPBinaryError::InvalidPaste, "NAME", "+");
    invocation_row = 2;
  }

  const auto unit = parse_source(ctx, std::move(input));
  REQUIRE(unit.declarations.size() == expected_count);
  CHECK(ctx.idents().text(unit.declarations.back().name) == "good");
  if (expected_count == 2) CHECK(ctx.idents().text(unit.declarations.front().name) == "lost");
  REQUIRE(ctx.diagnostics().count() == 1);
  const auto &[site, diagnostic] = *ctx.diagnostics().begin();
  CHECK(diagnostic.severity == Severity::Error);
  CHECK(diagnostic.message == expected_message);
  if (invocation_row) {
    const auto file = ctx.sources().find("main.c");
    CHECK(site.file == file);
    CHECK(site.span.lower() == support::Location(*invocation_row, 5));
    REQUIRE(diagnostic.notes.size() == 2);
    CHECK(diagnostic.notes[0].message == "in argument 'n' of macro 'DECL'");
    CHECK(diagnostic.notes[0].where.file == file);
    CHECK(diagnostic.notes[0].where.span.lower() == support::Location(0, 20));
    CHECK(diagnostic.notes[1].message == "in expansion of macro 'DECL'");
    CHECK(diagnostic.notes[1].where.file == file);
    CHECK(diagnostic.notes[1].where.span.lower() == support::Location(*invocation_row, 0));
  }
}
