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
#include <catch/catch.hpp>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"

using namespace c_parser_test;

TEST_CASE("C parser diagnoses invalid numeric constants",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "int fs = 1.5x; double fo = 1e999; int fe = 1.5e+; int big = 99999999999999999999;\n");
  // The parser declares each object before reading its initializer, so an invalid initializer keeps its object.
  REQUIRE(unit.declarations.size() == 4);
  // A message quotes a number as written.
  check_messages(ctx, to_string(InvalidFloatSuffix, "x"), to_string(FloatOutOfRange, "1e999"),
                 to_string(InvalidNumber, "1.5e+"), to_string(InvalidNumber, "99999999999999999999"));
  // The diagnostic for an invalid suffix covers only the suffix.
  const auto suffix = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == to_string(InvalidFloatSuffix, "x"); });
  REQUIRE(suffix != ctx.diagnostics().end());
  CHECK(suffix->first.span.upper().column - suffix->first.span.lower().column == 1);
}

TEST_CASE("C parser rejects mixed string prefixes and unencodable literals",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("unsigned a = sizeof(u\"a\" U\"b\"); unsigned b = sizeof(\"\xC2\" L\"c\");\n", MixedStringPrefixes,
                 UnconvertibleString);
}

TEST_CASE("C parser diagnoses invalid compound literals",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("struct Pt { int x, y; }; int nc;\n"
                 "int fv = ((struct Pt){.x = 7}).x; int *bc = (int[]){nc};\n"
                 "int bi = (void){}; int be = (int){1, 2}; int ba = (_Alignas(1) int){1};\n"
                 "int bs = (_Alignas(8) int)1; int bp = ++(int)nc;\n",
                 NotConstantInitializer, NotConstantInitializer, InvalidCompoundLiteralType,
                 to_string(ExcessInitializers, "scalar"), AlignasUnderaligned, AlignasInTypeName, ExpectedExpression);
}

TEST_CASE("C parser diagnoses invalid compound literal storage classes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("int fr = (register int){4}; constexpr int fc = (register int){4};\n"
                 "void g(int n) {\n"
                 "  int *ar = &(register int){5}; int tl = (thread_local int){6}; int sn = (static int){n};\n"
                 "  int cn = (constexpr int){n}; int ss = (static static int){1};\n"
                 "  int lt = (static int thread_local[]){1}; int cv = (constexpr volatile int){1};\n"
                 "  int al = (register _Alignas(8) int){1};\n"
                 "}\n",
                 FileScopeRegister, FileScopeRegister, AddressOfRegister, ThreadLocalNonGlobal, NotConstantInitializer,
                 NotConstantInitializer, ConflictingStorage, StorageInTypeName, ConstexprInvalidType, AlignasRegister);
}

TEST_CASE("C parser rejects a tag in a constexpr compound literal",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("void g(void) {\n"
                 "  int ct = (constexpr struct T { int a; }){1};\n"
                 "  int cb = (constexpr int){sizeof(struct U { int b; })};\n"
                 "}\n",
                 TagInUnderspecifiedDeclaration, TagInUnderspecifiedDeclaration);
}

TEST_CASE("C parser diagnoses invalid primary, unary, and binary expressions",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "typedef int T; int re(int); float fv; float fq;\n"
                                      "int ua = nothing; int ub = T;\n"
                                      "int io = re + 1; int fm = fv % 2; int ts = 1 +;\n"
                                      "int ni = ~fq; int mp = (1 + 2;\n");
  // The parser keeps re, fv, fq, and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 10);
  // A message quotes an identifier or operator as written.
  check_messages(ctx, to_string(UnknownIdentifier, "nothing"), to_string(TypedefAsExpression, "T"),
                 to_string(InvalidBinaryOperands, "+"), to_string(InvalidBinaryOperands, "%"), ExpectedExpression,
                 to_string(InvalidOperand, "~"), ExpectedRightParen);
}

TEST_CASE("C parser declares no library function for a __builtin_ name",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "void f(void) { __builtin_abort(); abort(); }\n");
  check_messages(ctx, to_string(UnknownIdentifier, "abort"));
}

TEST_CASE("C parser declares __func__ only inside functions, as an array",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("const char *name = __func__;\nvoid f(void) { char copy[] = __func__; __func__[0] = 'g'; }\n",
                 to_string(UnknownIdentifier, "__func__"), ArrayInitializerNotList, NotAssignable);
}

TEST_CASE("C parser diagnoses invalid uses of the variadic built-ins",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("typedef short s16; void fixed(__builtin_va_list ap) { __builtin_va_start(ap); }\n"
                 "void f(const __builtin_va_list constant, __builtin_va_list ap, int n, ...) {\n"
                 "  __builtin_va_end(n);\n"
                 "  __builtin_va_end((void *)0);\n"
                 "  __builtin_va_arg(constant, int);\n"
                 "  __builtin_va_copy(ap, n);\n"
                 "  __builtin_va_arg(ap, void);\n"
                 "  __builtin_va_arg(ap, int[2]);\n"
                 "  __builtin_va_arg(ap, s16);\n"
                 "}\n",
                 VaStartInFixedFunction, to_string(NotVaList, "__builtin_va_end"),
                 to_string(NotVaList, "__builtin_va_end"), to_string(NotVaList, "__builtin_va_arg"), InvalidAssignment,
                 InvalidVaArgType, InvalidVaArgType,
                 std::string{"'s16' {aka 'short'} is promoted to 'int' when passed through '...'"});
}

TEST_CASE("C parser diagnoses invalid uses of __builtin_offsetof",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("struct Rec { int bits : 3; int *link; int row[2]; }; int n;\n"
                 "int a = __builtin_offsetof(struct Rec, bits);\n"
                 "int b = __builtin_offsetof(struct Rec, row[n]);\n"
                 "int c = __builtin_offsetof(struct Rec, link[1]);\n"
                 "int d = __builtin_offsetof(struct Rec, none);\n"
                 "int e = __builtin_offsetof(struct Unknown, row);\n"
                 "int f = __builtin_offsetof(struct Rec, 1);\n",
                 to_string(SizeofTypeofBitField, "__builtin_offsetof"), NotConstant, NotConstant,
                 to_string(UnknownMember, "none"), InvalidMemberAccess, ExpectedName);
}

TEST_CASE("C parser diagnoses invalid conditional and assignment expressions",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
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
  check_messages(ctx, InvalidCondition, InvalidConditionalOperands, ExpectedColon, InvalidConditionalOperands,
                 NotAssignable, NotAssignable, to_string(InvalidBinaryOperands, "%="), InvalidAssignment,
                 InvalidConditionalOperands, NotAssignable, NotAssignable, NotAssignable, NotAssignable);
}

TEST_CASE("C parser diagnoses invalid increment expressions",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "const int cq = 1; void *vp;\n"
                                      "int inc_const = ++cq; int dec_const = cq--; int inc_void = vp++;\n"
                                      "struct S; struct S *sp; int inc_incomplete = sizeof((*sp)++);\n"
                                      "struct C { const int x; } c; int inc_member = sizeof(++c);\n");
  // The parser keeps every object, even if its initializer is invalid.
  REQUIRE(unit.declarations.size() == 9);
  check_messages(ctx, NotAssignable, NotAssignable, to_string(InvalidOperand, "++"), NotAssignable, NotAssignable);
}

TEST_CASE("C parser diagnoses invalid generic selections",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int dd = _Generic(1, default: 1, default: 2);\n"
                                      "int cc = _Generic(1, int: 1, signed int: 2);\n"
                                      "int ic = _Generic(1, void: 1, default: 2); int ia = _Generic(1, int[]: 1);\n"
                                      "int nf = _Generic(1, int(void): 1, default: 2);\n"
                                      "int nm = _Generic(1.5, int: 1); int mp = _Generic(1 int: 1);\n"
                                      "int mk = _Generic(1, int 1);\n"
                                      "int (*pa)[]; int ma = _Generic(pa, int (*)[3]: 1, int (*)[4]: 2);\n");
  // The parser keeps each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 10);
  check_messages(ctx, DuplicateDefaultAssociation, CompatibleAssociationTypes, IncompleteAssociationType,
                 IncompleteAssociationType, NonObjectAssociationType, NoMatchingAssociation, ExpectedComma,
                 ExpectedColon, MultipleMatchingAssociations);
}

TEST_CASE("C parser diagnoses invalid nullptr_t operands",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // Reading n is not constant, although each of its three conversions is valid. No other type converts to nullptr_t,
  // and relational operators reject it.
  const auto unit = parse_source(ctx, "typeof(nullptr) n; int *q = n; _Bool bn = n; typeof(nullptr) o = n;\n"
                                      "typeof(nullptr) m = 0; int i = nullptr; int r = nullptr < 1;\n");
  // The parser keeps n and each object whose initializer is invalid.
  REQUIRE(unit.declarations.size() == 7);
  check_messages(ctx, NotConstantInitializer, NotConstantInitializer, NotConstantInitializer, InvalidAssignment,
                 InvalidAssignment, to_string(InvalidBinaryOperands, "<"));
}

TEST_CASE("C parser rejects nullptr_t comparisons, conditionals and casts",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("typeof(nullptr) n; int *p; int c;\n"
                 "unsigned a = sizeof(n == p); unsigned b = sizeof(n == 1); unsigned r = sizeof(n < n);\n"
                 "unsigned x = sizeof(c ? nullptr : 0); unsigned y = sizeof(c ? n : 0);\n"
                 "unsigned i = sizeof((int)n); unsigned z = sizeof((typeof(n))0);\n"
                 "unsigned w = sizeof((typeof(n))p);\n",
                 to_string(InvalidBinaryOperands, "=="), to_string(InvalidBinaryOperands, "=="),
                 to_string(InvalidBinaryOperands, "<"), InvalidConditionalOperands, InvalidConditionalOperands,
                 InvalidCast, InvalidCast, InvalidCast);
}
