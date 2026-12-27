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
#include <utility>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/mask.hpp"

using namespace c_parser_test;

TEST_CASE("C parser sizes arrays from constant expressions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(
        ctx, "char ba[1 + 2 * 3], bb[(3 > 2) && (0 || 5)], bc[1 ? 2 : 1 / 0], bd[1 || 1 / 0], be[-1u > 0];\n"
             "char bf[(unsigned char)300], bg[sizeof(long) * 2], bh[7 % 3 << 1], bi[~0u >> 4], bj[5 > 3 ? 10 : 20];\n"
             "char bm[1 + (0 && 1 / 0)], bn[1 + (1uwb + 1uwb)], bk[2][3][2 * 2];\n"
             "char bp[(int)2.9 + 1], bq[(int)(2.9)];\n");
    REQUIRE_FALSE(ctx.has_errors());
    // A conditional skips the operand its condition does not select, and '&&' and '||' skip their right operand once
    // the left decides, because evaluating any of them would divide by zero. A bit-precise sum wraps at its own width.
    // A cast truncates a floating constant, even inside parentheses.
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

TEST_CASE("C parser diagnoses invalid array bounds", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int qa;\n"
                                      "int zq[1 - 1]; int ng[-1]; int nc[qa]; char tl[4294967296][1 / 0];\n"
                                      "int fc[1 << 40]; int fd[(int)(~0u >> 1) + 1];\n"
                                      "int ga[1 ? qa : 2]; int gb[(1, 2)]; int gc[1wb + 1wb];\n"
                                      "int nf[(int)(1.5 + 1)];\n");
  REQUIRE(unit.declarations.size() == 1);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(InvalidArrayBound),
      to_string(InvalidArrayBound),
      to_string(NotConstant),
      to_string(ConstantDivisionByZero),
      to_string(ConstantShiftOutOfRange),
      to_string(ConstantOverflow),
      to_string(NotConstant),
      to_string(NotConstant),
      to_string(ConstantOverflow),
      to_string(NotConstant),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser requires constant initializers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int qa; int nz = qa; int dz = 1 / 0; int *nr = &qa; int *ns = nr;\n"
                                      "float fv; float fy = fv + 1; int *nt = &*nr; int ov = (int)1e10;\n");
  // The parser declares each object before reading its initializer, so an invalid initializer keeps its object.
  REQUIRE(unit.declarations.size() == 9);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(NotConstantInitializer), to_string(ConstantDivisionByZero), to_string(NotConstantInitializer),
      to_string(NotConstantInitializer), to_string(NotConstantInitializer), to_string(ConstantOverflow),
  };
  check_messages(ctx, messages);
}

TEST_CASE("C parser checks arithmetic constant initializers", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "static int a = 1.0 < 2.0; static int b = (int)(1.5 + 1.0) + 1;\n"
                                      "static double d = 1 ? 1.0 : 2.0;\n"
                                      "static int ni = 1.5 < a; static int nz = (1.0 < 2.0) + 1 / 0;\n"
                                      "static double np = !&a; static int *pm = (int *)(1.0 < 2.0);\n"
                                      "static double sum = 1.0 + 2.0; static int sk = 0.0 && 1 / 0;\n"
                                      "static double sl = 1.5 ? 1.0 : a; static int oi = 1.0 / 0.0;\n");
  // Floating constants may be nested operands (C23 6.6p10). 'ni' fails because it reads the object 'a', and 'np'
  // because '&a' is not an arithmetic operand. 'nz' divides by zero. 'pm' casts '1.0 < 2.0' to a pointer, but a
  // comparison of floating constants is not an integer constant expression (C23 6.6p8, p11). 'sk' and 'sl' pass because
  // '1 / 0' after 0.0 and the object 'a' after 1.5 are never evaluated. 'oi' fails because infinity is outside the
  // range of int (C23 6.6p4, F.4p1).
  REQUIRE(unit.declarations.size() == 11);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(NotConstantInitializer), to_string(ConstantDivisionByZero), to_string(NotConstantInitializer),
      to_string(NotConstantInitializer), to_string(ConstantOverflow),
  };
  check_messages(ctx, messages);
  const auto sum = evaluate_arithmetic_constant(initializer_of(find_declaration(ctx, unit, "sum")));
  REQUIRE(sum);
  CHECK(std::get<FloatValue>(*sum).value == 3.0);
}

TEST_CASE("C parser checks address constants with an offset", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int a[4]; int *ip; int n; int *pa = a + 2, *pb = &a[1], *pc = 2 + a, *pd = &a[3] - 1;\n"
                        "int (*pe)[4] = &a + 1; int *pf = ip + 1; int *pg = &a[n];\n"
                        "struct { int m; } s; int *ph = &s.m;\n");
  // The parser declares each object before reading its initializer, so a rejected initializer keeps its object. A
  // subscript is the indirection of a sum, so '&a[1]' takes the same path as 'a + 1'. 'pf' and 'pg' read the objects
  // 'ip' and 'n' (C23 6.6p12).
  REQUIRE(unit.declarations.size() == 12);
  using enum ParseErrorCode;
  const std::array messages{to_string(NotConstantInitializer), to_string(NotConstantInitializer)};
  check_messages(ctx, messages);
}

TEST_CASE("C parser evaluates address constants to a base and an offset",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int a[4]; struct { char c; int m; } s;\n"
                                        "int *pa = a + 1, *pb = &s.m, *pc = &a[2] - 1, *pd = (int *)0x100;\n"
                                        "int (*pe)[4] = &a + 1;\n");
    check_messages(ctx, {});
    const auto address_of = [&](std::string_view name) {
      const auto address = evaluate_address_constant(initializer_of(find_declaration(ctx, unit, name)), layout);
      REQUIRE(address);
      return *address;
    };
    // The offsets scale by the size of int or of the pointed-to array. The padding before 'm' makes its offset the
    // alignment of int.
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 member_offset = layout.int_spec(IntKind::Int).align;
    const EntityID a = find_declaration(ctx, unit, "a").entity;
    CHECK(address_of("pa") == AddressConstant{a, int_size});
    CHECK(address_of("pb") == AddressConstant{find_declaration(ctx, unit, "s").entity, member_offset});
    CHECK(address_of("pc") == AddressConstant{a, int_size});
    CHECK(address_of("pe") == AddressConstant{a, 4 * int_size});
    // A converted integer has no base.
    CHECK(address_of("pd") == AddressConstant{{}, 0x100});
  }
}

TEST_CASE("C parser checks conditional address constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int a[4], b[4], n; int *ip; char *ca = (char *)&n; int *cb = (int *)0x10;\n"
                        "int *cc = 1 ? a : ip; int *cd = 1 ? 0 : a; int *ce = n ? a : b; int *cf = 1 ? ip : a;\n"
                        "int *cg = 1.5 ? a : ip; int *ch = 0.0 ? a : ip;\n");
  // A conditional checks only the operand it evaluates, so 'cc' and 'cg' pass, and 'cf' and 'ch' fail because they
  // evaluate the object 'ip'. 'ce' fails because its condition reads the object 'n'. 'ca' and 'cb' pass because a
  // pointer cast keeps an address constant or integer constant (C23 6.6p11, p12).
  REQUIRE(unit.declarations.size() == 12);
  using enum ParseErrorCode;
  const std::array messages{to_string(NotConstantInitializer), to_string(NotConstantInitializer),
                            to_string(NotConstantInitializer)};
  check_messages(ctx, messages);
}

TEST_CASE("C parser checks address constants converted to _Bool", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int a[4], n; _Bool bp = &n; _Bool bq = a; _Bool bx = (_Bool)&n;\n");
  // 'bp' and 'bq' initialize a _Bool from an address constant (C23 6.6p9), converted like simple assignment (C23
  // 6.7.10p12). 'bx' fails because its cast converts a pointer, which an arithmetic constant expression forbids (C23
  // 6.6p10).
  REQUIRE(unit.declarations.size() == 5);
  using enum ParseErrorCode;
  const std::array messages{to_string(NotConstantInitializer)};
  check_messages(ctx, messages);
}

TEST_CASE("C parser reads constexpr objects as named constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(
      ctx, "constexpr int n = 3; constexpr int *null = nullptr; static int *copy = null;\n"
           "constexpr unsigned char top = 255; constexpr float nan = 0.0 / 0.0;\n"
           "int a[n]; extern const int n; enum { E = n + 1 }; static_assert(E == 4);\n"
           "void f(int v) { constexpr double half = 0.5; static_assert((int)half == 0);\n"
           "  static int s = n; int *zero = n - n; switch (v) { case n:; }\n"
           "  for (constexpr int i = 0;;) {} }\n"
           "constexpr int ea = {1}; constexpr int ec = {1,}; constexpr int eb = {};\n"
           "constexpr int *en = {}; static int *ecopy = en; static_assert(ea == 1 && ec == 1 && eb == 0);\n"
           "struct P { int x, y; }; struct K { struct P p; int z; }; union W { int i; float f; };\n"
           "constexpr struct P cp = {1, 2}; constexpr struct P cz = {.y = 3}; constexpr struct P cn = {n, 4};\n"
           "constexpr struct K ck = {{4, 5}, 6}; constexpr union W cw = {.i = 7}; constexpr union W ce = {};\n"
           "constexpr char cs[] = \"hi\"; constexpr int ca[2] = {1, 2}; constexpr unsigned char cu[] = \"\\xff\";\n"
           "static_assert(cp.y == 2 && cz.x == 0 && cz.y == 3 && cn.x == 3 && ck.p.y == 5 && ck.z == 6);\n"
           "static_assert(cw.i == 7 && ce.i == 0 && sizeof cs == 3 && sizeof ca == 2 * sizeof(int));\n"
           "struct Z { int *p; }; constexpr struct Z cnull = {0}; static int *zcopy = cnull.p;\n"
           "struct Y { int a; union W u; }; constexpr struct Y cy = {1}; static_assert(cy.u.i == 0);\n");
  CHECK_FALSE(ctx.has_errors());
  CHECK(std::get<const ArrayType *>(find_declaration(ctx, unit, "a").type.type)->count == 3u);
  // The implicit 'const' qualifies the pointer, not the pointed-to type (C23 6.7.1p12).
  const auto &null = find_declaration(ctx, unit, "null").type;
  CHECK(null.qualifiers.is_const);
  CHECK_FALSE(pointee_of(null.type)->qualifiers.is_const);

  // RV32 has an unsigned 'char', so "\xff" does not fit a 'signed char' array.
  CompileContext bad_ctx(rv32_data_layout());
  parse_source(bad_ctx,
               "constexpr int x; constexpr volatile int v = 1; constexpr unsigned char c = 256;\n"
               "constexpr unsigned u = -1; constexpr float tenth = 0.1; constexpr int i = 1.5;\n"
               "constexpr int two = 2.0; int m; constexpr int *p = &m; constexpr int k = m;\n"
               "constexpr int self = self; constexpr int g(void); constexpr int ed = {{1}};\n"
               "void h(void) { register constexpr int r = 2; int *pr = &r; }\n"
               "struct V { volatile int v; }; constexpr struct V cv = {1}; constexpr signed char sc[] = {300};\n"
               "constexpr signed char sg[] = \"\\xff\"; struct Q { int *p; }; constexpr struct Q cq = {&m};\n"
               "struct R { int a; }; constexpr struct R cr = {m}; union W { int i; float f; };\n"
               "constexpr union W cw = {.f = 1.0f}; static_assert(cw.i == 0);\n"
               "constexpr int ba[2] = {1, 2}; static_assert(ba[0] == 1);\n"
               "struct Y { int a; union W u; }; constexpr struct Y cy = {1}; static_assert(cy.u.f == 0);\n"
               "struct R sr = {1}; constexpr struct R cr3 = sr;\n");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(ConstexprRequiresInitializer),
      to_string(ConstexprInvalidType),
      to_string(ConstexprNotRepresentable),
      to_string(ConstexprNotRepresentable),
      to_string(ConstexprNotRepresentable),
      to_string(ConstexprNotRepresentable),
      to_string(NotConstant),
      to_string(ConstexprPointerNotNull),
      to_string(NotConstantInitializer),
      to_string(AppearsInOwnInitializer, "self"),
      to_string(ConstexprNotVariable),
      to_string(TooManyBracesAroundScalar),
      to_string(AddressOfRegister),
      to_string(ConstexprInvalidType),
      to_string(ConstexprNotRepresentable),
      to_string(ConstexprNotRepresentable),
      to_string(ConstexprPointerNotNull),
      to_string(NotConstantInitializer),
      to_string(NotConstant),
      to_string(NotConstant),
      to_string(NotConstant),
      to_string(NotConstantInitializer),
  };
  check_messages(bad_ctx, messages);
}

TEST_CASE("C parser accepts a named constant as a structure initializer",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "struct P { int x, y; }; struct K { struct P p; int z; }; constexpr struct P cp = {1, 2};\n"
                    "constexpr struct P cq = cp; constexpr auto ct = cp; static struct P ss = cp;\n"
                    "constexpr typeof(nullptr) np = {}; static_assert(cq.y == 2 && ct.y == 2);\n"
                    "void g(void) { constexpr struct K gk = {cp, 3}; static_assert(gk.p.y == 2 && gk.z == 3); }\n");
  CHECK_FALSE(ctx.has_errors());
}

TEST_CASE("C parser rejects an address in an automatic constexpr object",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "struct Q { int *p; };\n"
                    "void g(void) { int l; constexpr struct Q cl = {&l}; }\n");
  check_messages(ctx, std::array{to_string(ParseErrorCode::ConstexprPointerNotNull)});
}

TEST_CASE("C parser checks static assertions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(
        ctx, "_Static_assert(sizeof(long) == 4, \"long is four\"); static_assert(1 || 1 / 0);\n"
             "_Static_assert(sizeof(int) == 4, \"int is four\");\n"
             "static_assert(sizeof(int) == 2); static_assert(0, \"a\" \"b\"); int after;\n"
             "static_assert((int)1.5 == 1); static_assert(0.0 && 1 / 0);\n"
             "struct S { static_assert(1); int x; }; struct T { int y; static_assert(0, \"member\"); };\n");
    // An assertion declares nothing, and recovery after a failed one consumes its ';'.
    CHECK(unit.declarations.size() == 1);
    // Each int size fails a different assertion, the second on Pep/10 and the first of the third line on RV32. The
    // diagnostic quotes the adjacent literals as written, joined by single spaces.
    using enum ParseErrorCode;
    const bool is_pep10 = layout.arch == pep10_data_layout().arch;
    const std::array messages{
        is_pep10 ? to_string(StaticAssertFailed, "\"int is four\"") : to_string(StaticAssertFailed),
        to_string(StaticAssertFailed, "\"a\" \"b\""),
        // C23 6.6p8 excludes a floating operand of '&&' from an integer constant expression.
        to_string(NotConstant),
        to_string(StaticAssertFailed, "\"member\""),
    };
    check_messages(ctx, messages);
  }
}

TEST_CASE("C parser diagnoses malformed static assertions", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int after;\n"
                                        "static_assert(after, \"x\"); static_assert(1, 2); static_assert 1;\n"
                                        "static_assert(1 / 0, \"d\"); static_assert(1, \"ok\"); int tail;\n");
    CHECK(unit.declarations.size() == 2);
    using enum ParseErrorCode;
    const std::array messages{
        to_string(NotConstant),
        to_string(ExpectedStringLiteral),
        to_string(ExpectedLeftParen),
        to_string(ConstantDivisionByZero),
    };
    check_messages(ctx, messages);
  }
}

TEST_CASE("C parser reads bit-precise integer types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "_BitInt(3) ba, *bb; unsigned _BitInt(sizeof(long) * 8) bc;\n"
                                        "const _BitInt(5) signed bd; _BitInt(2) unsigned be; typedef _BitInt(7) Word;\n"
                                        "Word bf; _BitInt(7) bg; unsigned bh = sizeof(_BitInt(9)); _BitInt(64) bi;\n");
    REQUIRE_FALSE(ctx.has_errors());
    const auto bit_int = [&](u16 width, bool is_unsigned) {
      return TypeRef{ctx.builtin_types().get(BitIntType{width, is_unsigned})};
    };
    const auto type_of = [&](std::string_view name) { return find_declaration(ctx, unit, name).type.type; };
    CHECK(type_of("ba") == bit_int(3, false));
    CHECK(type_of("bc") == bit_int(8u * layout.long_t.size, true));
    CHECK(type_of("bd") == bit_int(5, false));
    CHECK(find_declaration(ctx, unit, "bd").type.qualifiers.is_const);
    CHECK(type_of("be") == bit_int(2, true));
    CHECK(type_of("bi") == bit_int(max_bit_int_width, false));
    // Equal widths and signedness give one type, whether written through a typedef or as a second _BitInt(7).
    CHECK(type_of("bf") == bit_int(7, false));
    CHECK(type_of("bf") == type_of("bg"));
    CHECK(std::get<const PointerType *>(type_of("bb"))->pointee.type == bit_int(3, false));
    // A type name reads the same specifier. A 9-bit type occupies 2 bytes.
    const auto &size = unconverted(initializer_of(find_declaration(ctx, unit, "bh")));
    CHECK(std::get<SizeQueryExpression>(size.node).value == 2);
  }
}

TEST_CASE("C parser diagnoses invalid bit-precise integer types", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "int one; _BitInt(-1) ec;\n"
                                        "_BitInt(65) ed; _BitInt 3 ee; _BitInt(3) int ef; _BitInt(one) eg;\n"
                                        "_BitInt(3) unsigned tail;\n");
    CHECK(find_declaration(ctx, unit, "tail").type.type == TypeRef{ctx.builtin_types().get(BitIntType{3, true})});
    // Only signed or unsigned combines with _BitInt.
    using enum ParseErrorCode;
    const std::array messages{
        to_string(BitIntWidthTooSmall), to_string(BitIntWidthTooLarge), to_string(ExpectedLeftParen),
        to_string(ConflictingTypes),    to_string(NotConstant),
    };
    check_messages(ctx, messages);
  }
}

TEST_CASE("C parser reads enumeration constants", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    // E ends with a ',' and has an enumerator after a negative value.
    const auto unit =
        parse_source(ctx, "enum E { e0, e5 = 5, e6, en = -1, em, }; char ea[e6], ec[sizeof(enum { u0 })];\n"
                          "int ev = e6; enum E ex = e5; enum { u1 } ux; static_assert(em == 0);\n"
                          "enum { lo = -(int)(~0u >> 1) - 1, hi = (int)(~0u >> 1) }; static_assert(lo < hi);\n");
    REQUIRE_FALSE(ctx.has_errors());
    const auto type_of = [&](std::string_view name) { return find_declaration(ctx, unit, name).type.type; };
    CHECK(std::get<const ArrayType *>(type_of("ea"))->count == u64{6});
    CHECK(std::get<const ArrayType *>(type_of("ec"))->count == u64{layout.int_t.size});
    const auto &use = ignore_implicit_conversion(initializer_of(find_declaration(ctx, unit, "ev")));
    CHECK(ctx.idents().text(std::get<EnumerationConstant>(use.node).name) == "e6");
    // The underlying type is signed only if an enumerator is negative.
    const auto underlying_of = [&](std::string_view name) {
      return std::get<const EnumType *>(type_of(name))->underlying_type();
    };
    CHECK(underlying_of("ex") == ctx.builtin_types().get(IntKind::Int));
    CHECK(underlying_of("ux") == ctx.builtin_types().get(IntKind::UInt));

    // Before C23, every value must fit the target's int.
    CompileOptions options;
    options.std = CStd::C17;
    CompileContext c17(layout, options);
    parse_source(c17, "enum { top = (int)(~0u >> 1), over }; enum { wide = ~0u };\n"
                      "enum { under = -(long long)(int)(~0u >> 1) - 2 };\n");
    using enum ParseErrorCode;
    const std::array messages{
        to_string(EnumValueNotInt, "over"),
        to_string(EnumValueNotInt, "wide"),
        to_string(EnumValueNotInt, "under"),
    };
    check_messages(c17, messages);
  }
}

TEST_CASE("C parser types enumeration constants outside int", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    // KIND maps the standard type of its operand to a number, and each *_inside constant records the number for a type
    // inside the list. g keeps the type of f though its value fits int, while GCC types g as int.
    parse_source(ctx, "#define KIND(x) _Generic((x), int: 1, unsigned: 2, long: 3, unsigned long: 4,"
                      " long long: 5, unsigned long long: 6)\n"
                      "enum { a = (int)(~0u >> 1), b, b_inside = KIND(b) };\n"
                      "static_assert(b_inside == (sizeof(long) > sizeof(int) ? 3 : 5) && KIND(a) == 2);\n"
                      "enum { c = -1, d = 0x80000000u }; static_assert(KIND(c) == 5 && KIND(d) == 5);\n"
                      "enum { e = 0xffffffffffffffffull }; static_assert(KIND(e) == 6);\n"
                      "enum { f = -(long long)(int)(~0u >> 1) - 2, g, g_inside = KIND(g) };\n"
                      "static_assert(g_inside == 5);\n"
                      "enum { h = 0x100000000wb, h_inside = _Generic(h, _BitInt(34): 1, default: 0) };\n"
                      "static_assert(h_inside == 1 && KIND(h) == 6);\n"
                      "enum { o = (unsigned short)0xffff, o_inside = _Generic(o, unsigned short: 1, int: 2) };\n"
                      "static_assert(o_inside == (sizeof(short) < sizeof(int) ? 2 : 1));\n"
                      "enum { i = -1, j = 0xffffffffffffffffull };\n"
                      "enum { k = 0xffffffffffffffffull, l };\n"
                      "enum { m = 0x7fffffffffffffffll, n };\n");
    using enum ParseErrorCode;
    const std::array messages{
        to_string(EnumTooLarge),
        to_string(EnumeratorIncrementTooLarge, "l"),
        to_string(EnumeratorIncrementTooLarge, "n"),
    };
    check_messages(ctx, messages);
  }
}
