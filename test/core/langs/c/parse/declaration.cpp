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
#include <iterator>
#include <string_view>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/ast/printer.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/pragma_pack.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser retains declarations and macro sites",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(pep10_data_layout());

  SECTION("empty input") {
    CHECK(parse_source(ctx, "").declarations.empty());
    CHECK_FALSE(ctx.has_errors());
  }

  SECTION("macro-expanded declaration") {
    const auto unit = parse_source(ctx, "#define DECL(n) int n;\nDECL(first)\nint second, third;\n");
    REQUIRE_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 3);
    ctx.reset_short();

    const auto &first = unit.declarations[0];
    const auto &second = unit.declarations[1];
    CHECK(ctx.idents().text(first.name) == "first");
    CHECK(ctx.idents().text(second.name) == "second");
    CHECK(first.name != second.name);
    CHECK(first.type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
    CHECK(second.type == first.type);
    CHECK(unit.declarations[2].type_site.location == second.type_site.location);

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

  SECTION("retained pragmas") {
    const auto unit = parse_source(ctx, "#pragma pack(1)\nint _Pragma(\"pack(1)\") a;\n");
    CHECK_FALSE(ctx.has_errors());
    REQUIRE(unit.declarations.size() == 1);
    CHECK(ctx.idents().text(unit.declarations.front().name) == "a");
  }
}

TEST_CASE("C parser starts no pragma at a hash from a macro",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(pep10_data_layout());
  parse_source(ctx, "#define P # pragma pack(1)\nP int x;\n");
  check_messages(ctx, ExpectedSpecifier);
}

TEST_CASE("C parser rejects a typeof specifier beside another type",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(
      ctx, "typeof(int) long tl; typeof(int) typeof(long) tt; long typeof(int) lt; typeof(int) struct S s;\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, ConflictingTypes, ConflictingTypes, ConflictingTypes, ConflictingTypes);
}

TEST_CASE("C parser binds struct and union tags",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  // Tags have their own name space. The scope of a tag declared in a prototype ends at the ')'.
  const auto unit = parse_source(ctx, "struct S; const struct S *p; struct S *q; struct S; int S; union U *u;\n"
                                      "void f(struct T *); struct T *t; typedef struct R; const struct W;\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto record_of = [&](std::string_view name) {
    return get_as<RecordType>(pointee_of(find_declaration(ctx, unit, name).type.type)->type);
  };
  CHECK(record_of("p") == record_of("q"));
  CHECK_FALSE(record_of("p")->is_complete());
  CHECK(ctx.idents().text(record_of("p")->tag()) == "S");
  CHECK(record_of("u")->kind() == StructOrUnion::Union);
  const auto *prototype = get_as<FunctionType>(find_declaration(ctx, unit, "f").type.type);
  CHECK(get_as<RecordType>(pointee_of(prototype->parameters[0])->type) != record_of("t"));
}

TEST_CASE("C parser diagnoses invalid tags and empty declarations",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "struct S; union S; void f(union S *);\n"
                        "const struct S; typedef struct S; typedef struct S T; T; int; struct { int m; };\n"
                        "static struct S; static struct New;\n"
                        "struct S int x; struct; struct V {} struct {}\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, to_string(RedeclaredKind, "S"), to_string(RedeclaredKind, "S"), DeclaresNothing, DeclaresNothing,
                 DeclaresNothing, DeclaresNothing, DeclaresNothing, DeclaresNothing, ConflictingTypes, ExpectedName,
                 ExpectedSpecifier, ExpectedSpecifier);
  // The diagnostic points at the mismatched keyword, and its note at the first declaration of the tag.
  const auto &[where, diagnostic] = *ctx.diagnostics().begin();
  CHECK(where.span.lower() == support::Location(0, 10));
  REQUIRE(diagnostic.notes.size() == 1);
  CHECK(diagnostic.notes.front().where.span.lower() == support::Location(0, 7));
}

TEST_CASE("C parser diagnoses invalid enum tags and constants",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // 'enum { A };' and 'enum F { B };' need no declarator.
  const auto unit = parse_source(ctx, "enum { A }; enum F { B }; enum { C = C }; enum G; struct S; enum S { D };\n"
                                      "enum { H, H }; int ob; enum { ob }; enum J { K = sizeof(enum J) };\n"
                                      "enum L { M }; enum L { N }; enum L; enum { P Q };\n");
  REQUIRE(unit.declarations.size() == 1);
  check_messages(ctx, to_string(UnknownIdentifier, "C"), to_string(ForwardReferenceToEnum, "G"),
                 to_string(RedeclaredKind, "S"), to_string(Redefinition, "H"), to_string(RedeclaredKind, "ob"),
                 to_string(ForwardReferenceToEnum, "J"), to_string(IncompatibleRedefinition, "L"), DeclaresNothing,
                 ExpectedRightBrace);
}

TEST_CASE("C parser checks fixed underlying types",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // The declarations through 'enum E7' come from C23 6.7.2.2p18, with ULLONG_MAX written as its value. The later ones
  // test other rules.
  const auto unit =
      parse_source(ctx, "enum E1: short;\n"
                        "enum E2: short;\n"
                        "enum E3;\n"
                        "enum E4 : unsigned long long;\n"
                        "enum E1 : short { m11, m12 };\n"
                        "enum E1 x = m11;\n"
                        "enum E2 : long { m21, m22 };\n"
                        "enum E3 { m31, m32, m33 = sizeof(enum E3) };\n"
                        "enum E3 : int;\n"
                        "enum E4 : unsigned long long { m40 = sizeof(enum E4), m41 = 0xffffffffffffffffull, m42 };\n"
                        "enum E5 y;\n"
                        "enum E6 : long int z;\n"
                        "enum E7 : long int = 0;\n"
                        "enum B : bool { f, t }; static_assert(t == 1);\n"
                        "enum C : const int { c }; static_assert(_Generic(c, int: 1, default: 0));\n"
                        "enum L : short { l0, l1 = _Generic(l0, enum L: 1, default: 0) }; static_assert(l1);\n"
                        "enum : char { u0 }; enum R : short { r0 = -1, r1 } rv;\n"
                        "enum G : _BitInt(8) { g };\n"
                        "enum F { h }; enum H : enum F;\n"
                        "enum N : unsigned char { n = 256 };\n"
                        "enum O : bool { o = true, p };\n"
                        "enum L { l2 };\n"
                        "enum L : short { l3 };\n"
                        "struct S { enum T : int; int member; };\n"
                        "static enum U : int;\n"
                        "enum : int;\n"
                        "void parameter(enum V : long);\n");
  check_messages(ctx, to_string(ForwardReferenceToEnum, "E3"), to_string(EnumRedeclareTypeMismatch, "E2"),
                 to_string(ForwardReferenceToEnum, "E3"), to_string(EnumRedeclareFixedMismatch, "E3"),
                 to_string(EnumeratorWrapped, "m42"), to_string(ForwardReferenceToEnum, "E5"), EnumBaseInTypeSpecifier,
                 EnumBaseInTypeSpecifier, EnumInvalidUnderlying, EnumInvalidUnderlying,
                 to_string(EnumeratorTooLarge, "n"), to_string(EnumeratorWrapped, "p"),
                 to_string(EnumRedeclareFixedMismatch, "L"), to_string(IncompatibleRedefinition, "L"),
                 EnumBaseInTypeSpecifier, EnumBaseInTypeSpecifier, ExpectedLeftBrace, EnumBaseInTypeSpecifier);
  const auto *enumeration = get_as<EnumType>(find_declaration(ctx, unit, "rv").type.type);
  REQUIRE(enumeration->enumerators().size() == 2);
  CHECK(enumeration->enumerators()[0].value == u64{0xffff});
  CHECK(ctx.idents().text(enumeration->enumerators()[1].name) == "r1");

  CompileOptions options;
  options.std = LangStandard::C17;
  CompileContext c17(rv32_data_layout(), options);
  parse_source(c17, "enum : int { q };\n");
  check_messages(c17, EnumFixedUnderlyingTypeRequiresC23);
}

TEST_CASE("C parser completes struct and union definitions",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto unit = parse_source(ctx, "struct S { char c; int i; char d; } s; struct N { struct N *next; } n;\n"
                                        "struct F; struct F *f; struct F { int a, *b; }; struct F g;\n"
                                        "struct { char c; } u; union U { char c; int i; } w;\n"
                                        "struct O { struct I { int x; } i; }; struct I ii;\n"
                                        // C23 6.7.2.1 EXAMPLE 2 and EXAMPLE 4.
                                        "struct v { union { struct { int i, j; }; struct { long k, l; } w; };\n"
                                        "  int m; } v1; struct s { struct { int i; }; int a[]; } e4;\n"
                                        "struct { unsigned a : 1; int : 0; enum { EB } b : 1; _BitInt(7) c : 7;\n"
                                        "  struct { int : 1; int : 1; int d; }; } bf;\n");
    REQUIRE_FALSE(ctx.has_errors());
    const auto record_of = [&](std::string_view name) {
      return get_as<RecordType>(find_declaration(ctx, unit, name).type.type);
    };

    const u64 int_size = layout.int_t.size;
    const auto members = record_of("s")->members();
    REQUIRE(members.size() == 3);
    CHECK(ctx.idents().text(members[1].name) == "i");
    CHECK(pointee_of(record_of("n")->members()[0].type.type)->type == TypeRef{record_of("n")});
    // Defining a tag completes the record that earlier pointers point to.
    CHECK(pointee_of(find_declaration(ctx, unit, "f").type.type)->type == TypeRef{record_of("g")});
    CHECK(record_of("g")->members().size() == 2);
    CHECK_FALSE(static_cast<bool>(record_of("u")->tag()));
    CHECK(record_of("w")->layout().size == int_size);
    // A member list opens no scope, so a tag defined inside one stays visible.
    CHECK(record_of("ii")->is_complete());
    REQUIRE(record_of("v1")->members().size() == 2);
    CHECK_FALSE(static_cast<bool>(record_of("v1")->members()[0].name));
    CHECK(record_of("e4")->members().size() == 2);
    // The ':0' moves `b` to the next int, where `c` follows it in the same byte.
    const auto fields = record_of("bf")->members();
    REQUIRE(fields.size() == 5);
    CHECK_FALSE(static_cast<bool>(fields[1].name));
    CHECK(fields[1].width == u16{0});
    CHECK(fields[3].width == u16{7});
    CHECK(fields[3].offset == int_size);
    CHECK(fields[3].bit_offset == 1);
  }
}

TEST_CASE("C parser caps member alignment with #pragma pack",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:rv]") {
  CompileContext ctx(rv32_data_layout());
  // Sizes and alignments match GCC 15.2. A pack inside the braces applies to the record, as GCC reads the cap at the
  // '}'.
  const auto unit = parse_source(ctx, "#pragma pack(1)\n"
                                      "struct A { char c; int i; _Alignas(4) char d; } a;\n"
                                      "#pragma pack(push, 2)\n"
                                      "struct B { char c; int i; } b;\n"
                                      "#pragma pack(pop)\n"
                                      "struct C { char c; int i; } c;\n"
                                      "#pragma pack()\n"
                                      "struct D { char c; int i; } d;\n"
                                      "_Pragma(\"pack(2)\") struct E { char c; int i; } e;\n"
                                      "#pragma pack(1)\n"
                                      "struct F { char c; int i : 3; int j : 30; } f;\n"
                                      "#pragma pack(0)\n"
                                      "struct G { char c;\n#pragma pack(1)\n int i; } g;\n"
                                      "#pragma pack(0)\n"
                                      "struct H { char c; _Alignas(64) struct { char d; }; char e[70]; } h;\n"
                                      "#pragma pack(16)\n"
                                      "struct J { char c; _Alignas(64) char d; } j;\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto layout_of = [&](std::string_view name) {
    return cast_as<RecordType>(find_declaration(ctx, unit, name).type.type).layout();
  };
  CHECK(layout_of("a") == ObjectLayout{6, 1});
  CHECK(layout_of("b") == ObjectLayout{6, 2});
  CHECK(layout_of("c") == ObjectLayout{5, 1});
  CHECK(layout_of("d") == ObjectLayout{8, 4});
  CHECK(layout_of("e") == ObjectLayout{6, 2});
  CHECK(layout_of("f") == ObjectLayout{6, 1});
  CHECK(layout_of("g") == ObjectLayout{5, 1});
  CHECK(layout_of("h") == ObjectLayout{192, 64});
  CHECK(layout_of("j") == ObjectLayout{32, 16});
}

TEST_CASE("C parser warns about and ignores an invalid #pragma pack",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "#pragma pack(2)\n"
                                      "#pragma pack(3)\n#pragma pack(pop)\n#pragma pack(foo)\n#pragma pack(1\n"
                                      "#pragma pack(push, 2, 4)\n#pragma pack(pop, 2)\n#pragma pack\n"
                                      "#pragma other(1)\n"
                                      "struct A { char c; int i; } a;\n"
                                      "#pragma pack(1) junk\n"
                                      "struct B { char c; int i; } b;\n");
  CHECK_FALSE(ctx.has_errors());
  check_messages(ctx, to_string(PragmaPackWarning::AlignmentNotSmallPowerOfTwo, "3"),
                 to_string(PragmaPackWarning::PopWithoutMatchingPush),
                 to_string(PragmaPackWarning::UnknownPackAction, "foo"), to_string(PragmaPackWarning::MalformedPack),
                 to_string(PragmaPackWarning::MalformedPackPush), to_string(PragmaPackWarning::MalformedPackPop),
                 to_string(PragmaPackWarning::MissingLeftParenAfterPack),
                 to_string(PragmaPackWarning::JunkAtEndOfPack));
  const auto layout_of = [&](std::string_view name) {
    return cast_as<RecordType>(find_declaration(ctx, unit, name).type.type).layout();
  };
  CHECK(layout_of("a") == ObjectLayout{6, 2});
  CHECK(layout_of("b") == ObjectLayout{5, 1});
}

TEST_CASE("C parser discards GNU attributes in each position",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  constexpr std::string_view source =
      "\nA static A int A a A = 1, A *A const A b A;\n"
      "struct A S { A int A i A, A *j A; unsigned k : 3 A; struct { int l; } A; } A s A;\n"
      "enum A E { X A, Y A = 4 } A;\n"
      "typedef int T A;\n"
      "int f(A int x A, int (A *y)(void) A, int (A z)) A;\n"
      "A int f(int x, int (*y)(void), int z) {\n"
      "  A T t A = (A T)x;\n"
      "  for (int A i = 0; i < 2; ++i) A;\n"
      "  switch (x) { case 1: ++t; A; case 2: A int u; default: goto done; }\n"
      "done: A;\n"
      "  return t + sizeof(int *A);\n"
      "}\n";
  const auto tree_of = [&](std::string attributes) {
    CompileContext ctx(rv32_data_layout());
    const auto unit = parse_source(ctx, "#define A " + attributes + std::string(source));
    check_messages(ctx);
    return to_string(unit, ctx);
  };
  CHECK(tree_of("__attribute__((unused, , __const__)) __attribute((alloc_size((1), 2)))") == tree_of(""));
}

TEST_CASE("C parser diagnoses unknown, unsupported and malformed GNU attributes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // Parsing continues past 'packed' and 'aligned', so 'p' gets no other error.
  const auto unit = parse_source(ctx, "struct __attribute__((__packed__, aligned(2))) { char c; int i; } p;\n"
                                      "int a __attribute__((__bogus__(1, (2)), unused));\n"
                                      "int b __attribute__((unused(1);\n"
                                      "int c __attribute__((1));\n"
                                      "int d __attribute__(unused);\n"
                                      "int f(void) { __attribute__((unused)) return 1; }\n"
                                      "int last;\n");
  check_messages(ctx, to_string(UnsupportedAttribute, "packed"), to_string(UnsupportedAttribute, "aligned"),
                 std::string("'bogus' attribute directive ignored"), ExpectedRightParen, ExpectedName,
                 ExpectedLeftParen, ExpectedSpecifier);
  CHECK(ctx.idents().text(unit.declarations.back().name) == "last");
}

TEST_CASE("C parser accepts attribute specifiers in each position of C23",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  constexpr std::string_view source = "\nA static int A a A = 1, *A const b A;\n"
                                      "struct A S { A int A i A, *A j; A unsigned k A : 3; struct { int l; }; } A s;\n"
                                      "enum A E { X A, Y A = 4 } A;\n"
                                      "A typedef int T A;\n"
                                      "A int f A (A int A x A, A int (*A y A)(A int) A, int [3] A) A;\n"
                                      "A int f(int x, int (*y)(int), int *z) {\n"
                                      "  A T A t A = (T A *A)z == 0;\n"
                                      "  for (A int i = 0; i < 2; ++i) A {}\n"
                                      "  if (t) A ++t; else A { A return 1; }\n"
                                      "  A switch (x) { A case 1: ++t; A default: goto done; }\n"
                                      "A done: ;\n"
                                      "  return t + sizeof(int *A);\n"
                                      "}\n";
  const auto tree_of = [&](std::string attributes) {
    CompileContext ctx(rv32_data_layout());
    const auto unit = parse_source(ctx, "#define A " + attributes + std::string(source));
    check_messages(ctx);
    return to_string(unit, ctx);
  };
  CHECK(tree_of("[[]] [[gnu::unused, , __gnu__::__const__([1], {2; 3}, (4))]]") == tree_of(""));
}

TEST_CASE("C parser warns about uses of deprecated names",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  const auto deprecated = [](std::string name, std::string message = "") {
    return "'" + name + "' is deprecated" + (message.empty() ? "" : ": " + message);
  };
  SECTION("Each kind of entity") {
    check_messages(
        "[[deprecated(\"a\" \"b\")]] extern int object; extern int object;\n"
        "[[deprecated]] typedef int Name; typedef int Name; Name use;\n"
        "struct [[deprecated]] Tag; struct Tag { struct Tag *next; int m [[deprecated]]; }; struct Tag tag;\n"
        "enum { Constant [[deprecated]] };\n"
        "[[deprecated]] void function(void);\n"
        "void f([[deprecated]] int parameter) {\n"
        "  object = Constant; tag.m = parameter; function(); sizeof(object);\n"
        "}\n",
        deprecated("Name"), deprecated("Tag"), deprecated("object", "ab"), deprecated("Constant"), deprecated("m"),
        deprecated("parameter"), deprecated("function"), deprecated("object", "ab"));
  }
  SECTION("GNU attributes in each position") {
    check_messages("__attribute__((deprecated(\"text\"))) int before; int after __attribute__((__deprecated__));\n"
                   "int first, __attribute__((deprecated(\"left\"))) second __attribute__((deprecated(\"right\")));\n"
                   "int (__attribute__((deprecated)) grouped);\n"
                   "struct Tag { int m __attribute__((deprecated)); } __attribute__((deprecated)); struct Tag tag;\n"
                   "[[gnu::deprecated(\"scoped\")]] int scoped;\n"
                   "int f(void) {\n"
                   "  __attribute__((deprecated())) int local = 0;\n"
                   "  return before + after + second + grouped + tag.m + scoped + local;\n"
                   "}\n"
                   "int g(int n) {\n"
                   "  switch (n) { case 0: __attribute__((deprecated)) int labeled; return labeled; }\n"
                   "  L: __attribute__((deprecated)) int unmarked = 0; return unmarked;\n"
                   "}\n",
                   deprecated("Tag"), deprecated("before", "text"), deprecated("after"), deprecated("second", "left"),
                   deprecated("grouped"), deprecated("m"), deprecated("scoped", "scoped"), deprecated("local"),
                   deprecated("labeled"));
  }
  SECTION("A deprecated entity may use other deprecated names") {
    check_messages("[[deprecated]] typedef int Name; [[deprecated]] int object;\n"
                   "[[deprecated]] Name f(Name parameter) { return object; }\n"
                   "int g(void) __attribute__((deprecated)); int g(void) { return object; }\n"
                   "struct S { [[deprecated]] Name m; __attribute__((deprecated)) Name n; };\n"
                   "__attribute__((deprecated)) Name x; enum { A [[deprecated]], B [[deprecated]] = A };\n"
                   "int h(void) { return object; }\n",
                   deprecated("object"));
  }
}

TEST_CASE("C parser warns about discarded nodiscard results",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  const auto ignored = [](std::string source) {
    return "ignoring return value of " + source + ", declared with attribute 'nodiscard'";
  };
  const std::string declarations = "[[nodiscard(\"why\")]] int f(void); int f(void);\n"
                                   "typedef struct [[nodiscard]] S { int a; } record; record s(void);\n"
                                   "enum [[nodiscard]] E { A }; enum E (*pointer)(void);\n"
                                   "int * __attribute__((warn_unused_result)) g(void); int c;\n";
  const auto f = ignored("'f'") + ": \"why\"";
  const std::string g = "ignoring return value of 'g' declared with attribute 'warn_unused_result'";
  SECTION("Discarded") {
    check_messages(declarations + "void h(void) {\n"
                                  "  f(); s(); pointer(); g();\n"
                                  "  (f()); (&f)(); (int)f(); f(), c++; c, f();\n"
                                  "  for (f(); c; f());\n"
                                  "}\n",
                   f, ignored("type 'record' {aka 'struct S'}"), ignored("type 'enum E'"), g, f, f, f, f, f, f, f);
  }
  SECTION("Used or cast to void") {
    check_messages(declarations + "int h(void) { (void)f(); (void)(c, s()); c = f(); s().a; return *g(); }\n");
  }
}

TEST_CASE("C parser diagnoses misplaced, unknown and malformed attribute specifiers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  const auto ignored = [](std::string name) { return "'" + name + "' attribute ignored"; };
  const std::string misplaced_fallthrough = "attribute 'fallthrough' not preceding a case label or default label";
  {
    CompileContext ctx(rv32_data_layout());
    // Each standard attribute appears where C23 allows it.
    parse_source(ctx,
                 "struct [[nodiscard(\"a\" \"b\"), deprecated]] S { [[maybe_unused]] int i [[deprecated]]; };\n"
                 "struct [[deprecated]] S; enum [[__nodiscard__]] E { X [[maybe_unused]] };\n"
                 "[[_Noreturn, nodiscard]] int f [[deprecated(\"c\")]] ([[maybe_unused]] int) [[unsequenced]];\n"
                 "typedef int F(void); F [[reproducible]] *p; [[deprecated]] typedef int T;\n"
                 "void g(int n) {\n"
                 "  switch (n) { case 0: [[fallthrough]]; case 1: { [[fallthrough]]; } [[maybe_unused]] case 2:; }\n"
                 "  switch (n) { case 0: if (n) { [[fallthrough]]; } else { n = 1; } default:; }\n"
                 "  switch (n) { case 0: __attribute__((fallthrough)); case 1: [[gnu::fallthrough]]; default:; }\n"
                 "}\n");
    check_messages(ctx);
  }
  {
    CompileContext ctx(rv32_data_layout());
    parse_source(ctx, "[[noreturn]] int a [[nodiscard]]; int b[1] [[deprecated]]; int *[[deprecated]] c;\n"
                      "int [[maybe_unused]] d; [[unsequenced]] int e(void) [[noreturn]];\n"
                      "struct [[nodiscard]] S; [[deprecated]] struct T { int i [[noreturn]]; };\n"
                      "static struct [[deprecated]] S; const struct [[]] S;\n"
                      "static struct [[deprecated]] V { int i; };\n"
                      "struct U { [[maybe_unused]] struct { int i; }; };\n"
                      "[[bogus(1)]] int g; [[hal::daisy, gnu::daisy]] int h; [[fallthrough]];\n"
                      "void f(int n) {\n"
                      "  [[fallthrough]]; [[deprecated]] n = 1; [[nodiscard]] L: ;\n"
                      "  switch (n) { case 0: [[fallthrough]]; n = 2; case 1: [[fallthrough]]; [[]] int i; }\n"
                      "  switch (n) { case 0: if (n) { [[fallthrough]]; } else { [[fallthrough]]; } n = 1; }\n"
                      "  switch (n) { case 0: while (n) { [[fallthrough]]; } case 1: [[fallthrough]]; M: case 2:; }\n"
                      "  switch (n) { case 0: switch (n) { case 0: [[fallthrough]]; } case 1:; }\n"
                      "}\n");
    check_messages(ctx, ignored("noreturn"), ignored("nodiscard"), ignored("deprecated"), ignored("deprecated"),
                   ignored("maybe_unused"), ignored("unsequenced"), ignored("noreturn"), ignored("nodiscard"),
                   ignored("deprecated"), ignored("noreturn"),
                   std::string("invalid use of attributes in empty declaration"),
                   std::string("invalid use of attributes in empty declaration"), ignored("maybe_unused"),
                   ignored("bogus"), std::string("'hal::daisy' scoped attribute directive ignored"),
                   std::string("'gnu::daisy' scoped attribute directive ignored"), ignored("fallthrough"),
                   ignored("fallthrough"), ignored("deprecated"), ignored("nodiscard"), misplaced_fallthrough,
                   misplaced_fallthrough, misplaced_fallthrough, misplaced_fallthrough, misplaced_fallthrough,
                   misplaced_fallthrough, misplaced_fallthrough);
  }
  for (const auto standard : {LangStandard::C17, LangStandard::C23}) {
    CompileOptions options;
    options.std = standard;
    CompileContext ctx(rv32_data_layout(), options);
    // Warn about a misplaced GNU fallthrough attribute as about a standard one.
    parse_source(
        ctx, "void f(int n) {\n"
             "  __attribute__((fallthrough)); L: __attribute__((fallthrough));\n"
             "  switch (n) { case 0: __attribute__((fallthrough)); n = 1; __attribute__((fallthrough)); n = 2; }\n"
             "  switch (n) { case 0: if (n) __attribute__((__fallthrough__)); n = 3; }\n"
             "  switch (n) { case 0: if (n) M: __attribute__((fallthrough)); if (n) case 1: "
             "__attribute__((fallthrough)); }\n"
             "  switch (n) { case 0: [[gnu::fallthrough]] n = 4; if (n) case 1: __attribute__((fallthrough)) n = 5; }\n"
             "}\n");
    check_messages(ctx, ignored("fallthrough"), ignored("fallthrough"), misplaced_fallthrough, misplaced_fallthrough,
                   misplaced_fallthrough, ignored("fallthrough"), misplaced_fallthrough, ignored("fallthrough"),
                   ignored("fallthrough"));
  }
  {
    CompileContext ctx(rv32_data_layout());
    const auto unit = parse_source(ctx, "struct [[deprecated]] S *a;\n"
                                        "[[maybe_unused(1)]] int b;\n"
                                        "[[nodiscard()]] int c(void);\n"
                                        "[[gnu::packed]] int d;\n"
                                        "[[hal::x(])]] int e;\n"
                                        "[[1]] int g;\n"
                                        "void f(void) { while (0) [[]]; }\n"
                                        "[[deprecated]] _Static_assert(1, \"\");\n"
                                        "int last;\n");
    check_messages(ctx, ExpectedSemicolon, to_string(AttributeTakesNoArguments, "maybe_unused"), ExpectedStringLiteral,
                   to_string(UnsupportedAttribute, "packed"),
                   std::string("'hal::x' scoped attribute directive ignored"), ExpectedRightParen, ExpectedName,
                   ExpectedExpression, ExpectedSpecifier);
    CHECK(ctx.idents().text(unit.declarations.back().name) == "last");
  }
}

TEST_CASE("C parser diagnoses invalid member lists",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "struct D { int a; }; struct D { long a; };\n"
                        "struct M { int a; char a; };\n"
                        "struct I { struct I self; }; struct V { void v; }; struct G { int g(void); };\n"
                        "struct N { struct N { int a; } b; };\n"
                        "struct Q { static int q; }; struct R { int; };\n"
                        "struct H { char a[0x7fffffff]; char b[0x7fffffff]; char c[2]; };\n"
                        "struct A { static_assert(1); };\n"
                        "struct X { int n; int x[]; int b; };\n"
                        "struct Y { int y[]; }; union Z { int n; int z[]; };\n"
                        "struct F { int n; int a[]; }; union U { struct F f; };\n"
                        "struct W { union U u; }; struct F two[2];\n"
                        "struct K { int k; struct { int k; }; };\n"
                        "struct L { union { struct { int l; }; }; int l; };\n"
                        "typedef struct { int x; } t; struct J { t; }; struct O { struct P { int x; }; };\n"
                        "struct B { int n; union { struct F f; }; };\n"
                        "struct E { int n; int e[]; struct { int y; }; };\n"
                        "struct b1 { int a : 1.5; }; struct b2 { int : -1; }; struct b3 { _Bool b : 2; };\n"
                        "struct b4 { int d : 0; }; struct b5 { float : 3; };\n"
                        "struct b6 { int : 3; }; struct b7 { int : 3; int g[]; };\n");
  CHECK(unit.declarations.empty());
  check_messages(ctx, to_string(IncompatibleRedefinition, "D"), to_string(DuplicateMember, "a"),
                 to_string(IncompleteMember, "self"), to_string(IncompleteMember, "v"), to_string(FunctionMember, "g"),
                 to_string(Redefinition, "N"), StorageInTypeName, ExpectedName, RecordTooLarge, NoNamedMembers,
                 to_string(FlexibleArrayNotAtEnd, "x"), to_string(FlexibleArrayEmptyStruct, "y"),
                 to_string(IncompleteMember, "z"), to_string(FlexibleArrayInStruct, "u"), FlexibleArrayInArray,
                 to_string(DuplicateMember, "k"), to_string(DuplicateMember, "l"), ExpectedName, ExpectedName,
                 FlexibleArrayInStruct, to_string(FlexibleArrayNotAtEnd, "e"), NotConstant, BitFieldHasNegativeWidth,
                 BitFieldWidthExceedsTypeWidth, to_string(BitFieldHasZeroWidth, "d"), NotIntegralTypeBitField,
                 NoNamedMembers, to_string(FlexibleArrayEmptyStruct, "g"));
  // Each note points at the name in the earlier declaration.
  auto diagnostic = ctx.diagnostics().begin();
  REQUIRE(diagnostic->second.notes.size() == 1);
  CHECK(diagnostic->second.notes.front().where.span.lower() == support::Location(0, 7));
  ++diagnostic;
  REQUIRE(diagnostic->second.notes.size() == 1);
  CHECK(diagnostic->second.notes.front().where.span.lower() == support::Location(1, 15));
}

TEST_CASE("C parser compares a repeated struct, union or enum definition",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  for (const auto standard : {LangStandard::C17, LangStandard::C23}) {
    CAPTURE(standard);
    CompileOptions options;
    options.std = standard;
    CompileContext ctx(rv32_data_layout(), options);
    // Lines 1 to 3 are valid examples from C23 6.7.2.3p7, and lines 4 to 6 are invalid examples from p8. Line 7 nests
    // a definition inside the redefinition of the same tag. Line 8 is a valid enum example from p7. Line 9 changes a
    // value. Line 10 drops an enumerator from one enumeration and adds an enumerator to another. Line 11 redeclares a
    // constant in a second untagged enumeration and under a second tag. Line 12 changes -1 to 0xffffffff, which has the
    // same 32 bits. In line 13, the second `v1` is implicit and needs the type `v0` already has to hold its value. Line
    // 14 defines a tag inside its own first definition.
    parse_source(ctx, "union bar { int x; float y; }; union bar { float y; int x; };\n"
                      "typedef struct q { int x; } q_t; typedef struct q { int x; } q_t;\n"
                      "struct S { int x; }; struct T { struct S s; }; struct S { int x; }; struct T { struct S s; };\n"
                      "struct foo { int (*p)[3]; }; struct foo { int (*p)[]; };\n"
                      "union u { int x; float y; }; union u { int z; float y; };\n"
                      "typedef struct { int x; } r_t; typedef struct { int x; } r_t;\n"
                      "struct P { struct P *p; }; struct P { struct P { struct P *p; } *p; };\n"
                      "enum X { A = 1, B = 1 + 1 }; enum X { B = 2, A = 1 };\n"
                      "enum Y { C = 1, D = 2 }; enum Y { C = 1, D = 3 };\n"
                      "enum Z { E, F }; enum Z { E }; enum W { G }; enum W { G, H };\n"
                      "enum { I }; enum { I }; enum R { J = 1 }; enum Q { J = 1 };\n"
                      "enum N { n0 = -1 }; enum N { n0 = 0xffffffff };\n"
                      "enum V { v0 = 0x7fffffffffffffff, v1 = 0x8000000000000000u }; "
                      "enum V { v0 = 0x7fffffffffffffff, v1 };\n"
                      "enum T2 { t1 = sizeof(enum T2 { t2 }) };\n");
    // C23 accepts lines 1 to 3, 8 and 13, which redefine tags with the same members or enumerators.
    if (standard == LangStandard::C17)
      check_messages(ctx, to_string(Redefinition, "bar"), to_string(Redefinition, "q"), to_string(Redefinition, "S"),
                     to_string(Redefinition, "T"), to_string(Redefinition, "foo"), to_string(Redefinition, "u"),
                     to_string(ConflictingTypedef, "r_t"), to_string(Redefinition, "P"), to_string(Redefinition, "X"),
                     to_string(Redefinition, "Y"), to_string(Redefinition, "Z"), to_string(Redefinition, "W"),
                     to_string(Redefinition, "I"), to_string(Redefinition, "J"), to_string(EnumeratorNotInt, "n0"),
                     to_string(EnumeratorNotInt, "v0"), to_string(EnumeratorNotInt, "v0"),
                     to_string(Redefinition, "T2"));
    else
      check_messages(ctx, to_string(IncompatibleRedefinition, "foo"), to_string(IncompatibleRedefinition, "u"),
                     to_string(ConflictingTypedef, "r_t"), to_string(Redefinition, "P"),
                     to_string(IncompatibleRedefinition, "Y"), to_string(IncompatibleRedefinition, "Z"),
                     to_string(IncompatibleRedefinition, "W"), to_string(Redefinition, "I"),
                     to_string(Redefinition, "J"), to_string(IncompatibleRedefinition, "N"),
                     to_string(Redefinition, "T2"));
  }
}

TEST_CASE("C parser rejects a structure repeated with a different layout",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // The pack moves the second member of `S` alone.
  parse_source(ctx, "struct S { char c; int i; }; struct T { char c; };\n"
                    "#pragma pack(1)\n"
                    "struct S { char c; int i; }; struct T { char c; };\n");
  check_messages(ctx, to_string(IncompatibleRedefinition, "S"));
}

TEST_CASE("C parser diagnoses invalid declaration specifiers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "short float bad; static extern int lost; inline int alias;\n"
                                      "typedef void V; typedef int T; typedef long T; T int y;\n"
                                      "typedef int \\u00e9t; int \\u00e9t;\n"
                                      "register int n;\n"
                                      "typedef thread_local int U; thread_local void g(void); auto int fa;\n"
                                      "auto ax; void p(thread_local int q); int ns[sizeof(thread_local int)];\n"
                                      "extern constexpr int ec = 1; auto constexpr int ac = 1;\n"
                                      "constexpr constexpr int cc = 1; static thread_local constexpr int ct = 1;\n"
                                      "void cp(register constexpr int q); int cs[sizeof(constexpr int)];\n"
                                      "typedef _Noreturn void TN(void); void np(_Noreturn int q);\n"
                                      "int ni[sizeof(inline int)]; inline struct IS { int m; };\n"
                                      "_Alignas(3) int a3; _Alignas(0x20000000) int a29; _Alignas(1) int a1;\n"
                                      "_Alignas(void) int av; typedef _Alignas(8) int T8; _Alignas(8) void fv(void);\n"
                                      "struct AB { _Alignas(8) int b : 1; }; struct AU { _Alignas(1) int m; };\n"
                                      "void ap(_Alignas(8) int q); int as[sizeof(_Alignas(8) int)];\n"
                                      "enum AE : _Alignas(8) int { ae };\n"
                                      "typedef auto T9 = 1; void aq(auto q); int aw[sizeof(auto)];\n"
                                      "auto m1 = 1, m2 = 2; auto *ip = &m1; auto af(void);\n");
  CHECK(unit.declarations.empty());
  // A message quotes an identifier as written.
  check_messages(ctx, ConflictingTypes, ConflictingStorage, InlineNonFunction, to_string(ConflictingTypedef, "T"),
                 ConflictingTypes, to_string(RedeclaredKind, "\\u00e9t"), FileScopeRegister, ConflictingStorage,
                 ThreadLocalFunction, FileScopeAuto, to_string(AutoRequiresInitializer, "ax"), ParameterStorage,
                 StorageInTypeName, ConflictingStorage, ConflictingStorage, ConflictingStorage, ConflictingStorage,
                 ParameterStorage, StorageInTypeName, NoreturnNonFunction, NoreturnNonFunction, InlineNonFunction,
                 InlineNonFunction, AlignmentNotPowerOfTwo, AlignmentTooLarge, AlignasUnderaligned,
                 to_string(InvalidSizeOperand, "_Alignas"), AlignasWrongDeclType, AlignasWrongDeclType, AlignasBitField,
                 AlignasUnderaligned, AlignasParameter, AlignasInTypeName, AlignasInTypeName, ConflictingStorage,
                 ParameterStorage, StorageInTypeName, AutoMultipleDeclarators, AutoRequiresIdentifier,
                 AutoRequiresIdentifier);
  CHECK(ctx.diagnostics().begin()->first.span.lower() == support::Location(0, 6));
}

TEST_CASE("C parser diagnoses incompatible redeclarations and linkage",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "extern int ra[]; int ra[3]; int ra[4]; int re(int); int re(long); int rg(); int rg(int);\n"
                        "static int la; int la; int lb; static int lb; static int lc; extern int lc;\n"
                        "static int ld(); int ld();\n");
  // The parser keeps each compatible redeclaration and rejects the others.
  REQUIRE(unit.declarations.size() == 10);
  const auto redeclared = [](std::string_view name) { return to_string(IncompatibleRedeclaration, name); };
  check_messages(ctx, redeclared("ra"), redeclared("re"), redeclared("rg"), to_string(ConflictingLinkage, "la"),
                 to_string(ConflictingLinkage, "lb"));
  // The note points at the latest earlier declaration.
  const auto conflict = std::ranges::find_if(
      ctx.diagnostics(), [&](const auto &entry) { return entry.second.message == redeclared("ra"); });
  REQUIRE(conflict != ctx.diagnostics().end());
  REQUIRE(conflict->second.notes.size() == 1);
  CHECK(conflict->second.notes.front().message == "previous declaration of 'ra' is here");
  CHECK(conflict->second.notes.front().where.span.lower() == support::Location(0, 21));

  // An identifier has at most one external definition (C23 6.9p3, p5), and mixed linkage is undefined (C23 6.2.2p7). A
  // tentative definition with internal linkage needs a complete type (C23 6.9.2p3). A file-scope 'constexpr' object has
  // internal linkage (C23 6.2.2p3). An 'inline' function with external linkage must be defined in its translation unit
  // (C23 6.7.4p7), and so must a function with internal linkage used in an expression, except in the operand of
  // 'sizeof' or 'typeof' (C23 6.9p3). An inline definition must not define a modifiable static object or refer to
  // an identifier with internal linkage (C23 6.7.4p3).
  check_messages("int u = 1; int u = 2; void v(void) {} void v(void) {}\n"
                 "static int c[]; void g(void) { extern int y; } static int y; struct U s;\n"
                 "constexpr int ce = 1; const int ce;\n"
                 "inline void never(void); void never(void);\n"
                 "inline void count(void) { static int n; static const int one = 1; }\n"
                 "static int hid; inline int reads(void) { return hid; } inline int late_read(void) { return hid; }\n"
                 "extern int late_read(void);\n"
                 "inline void late(void) { static int n; } extern void late(void);\n"
                 "static inline void own(void) { static int n; }\n"
                 "static int lost(void); int uses(void) { return 0 ? lost() : lost(); }\n"
                 "static int size(void); int skips(void) { typeof(size()) n = sizeof(size()); return n; }\n"
                 "_Alignas(8) int am; _Alignas(4) int am; void r(void) { register _Alignas(8) int q; }\n",
                 to_string(Redefinition, "u"), to_string(Redefinition, "v"), to_string(UnknownStorageSize, "c"),
                 to_string(ConflictingLinkage, "y"), to_string(UnknownStorageSize, "s"),
                 to_string(ConflictingLinkage, "ce"), to_string(UndefinedInline, "never"), StaticLocalInExternInline,
                 std::string("'hid' is static but used in inline function 'reads' which is not static"),
                 std::string("'lost' used but never defined"), to_string(AlignasMismatch, "am"), AlignasRegister);

  // Declarations of one object must agree on 'thread_local' (C23 6.7.1p3). An address constant points only to an object
  // of static storage duration (C23 6.6p11).
  check_messages("thread_local int m; int m; int k; thread_local int k; static int *pm = &m;\n"
                 "void w(void) { thread_local int a; auto static int b; }\n"
                 "void y(void) { for (static thread_local int i = 0;;) {} }\n",
                 to_string(NonThreadLocalFollowsThreadLocal, "m"), to_string(ThreadLocalFollowsNonThreadLocal, "k"),
                 NotConstantInitializer, ThreadLocalNonGlobal, ConflictingStorage, NonLocalVariableInFor);

  // The first 'struct T' has prototype scope, so the prototypes use distinct records, which C23 makes compatible.
  for (const auto standard : {LangStandard::C11, LangStandard::C23}) {
    CAPTURE(standard);
    CompileOptions options;
    options.std = standard;
    CompileContext standard_ctx(rv32_data_layout(), options);
    parse_source(standard_ctx, "void f(struct T { int x; } *p); struct T { int x; }; void f(struct T *p);\n"
                               "_Thread_local int tl; constexpr int ce = 1;\n");
    // Before C23, 'constexpr' is an identifier.
    if (standard == LangStandard::C11) check_messages(standard_ctx, redeclared("f"), ExpectedSpecifier);
    else CHECK_FALSE(standard_ctx.has_errors());
  }
}

TEST_CASE("C parser diagnoses invalid initializers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "typedef int Ti = 2; void fi(void) = 3; int ai[2] = 1;\n"
                        "int *nr; int *ib = 1; char *ic = nr;\n"
                        "struct P { int x; } pa; struct P pb = 1;\n"
                        "auto br = {}; auto bw = {{1}}; auto bv = {1, 2}; auto bs = {bs};\n"
                        "auto self = self; constexpr int sn = sizeof sn;\n"
                        "struct B { int f : 3; } bb; auto bf = bb.f; auto ms = (struct { int x; } *)0;\n"
                        "constexpr struct Q { int m; } *cq = 0; constexpr struct U *cu = 0; restrict auto rr = 1;\n"
                        "void bx(void) { extern auto e = 1; }\n");
  // The parser keeps an object or function whose initializer is invalid, but not a typedef.
  REQUIRE(unit.declarations.size() == 9);
  check_messages(ctx, NotInitializable, NotInitializable, ArrayInitializerNotList, InvalidAssignment, InvalidAssignment,
                 InvalidAssignment, ExpectedExpression, TooManyBracesAroundScalar,
                 to_string(ExcessInitializers, "scalar"), to_string(AppearsInOwnInitializer, "bs"),
                 to_string(AppearsInOwnInitializer, "self"), to_string(AppearsInOwnInitializer, "sn"), AutoBitField,
                 TagInUnderspecifiedDeclaration, TagInUnderspecifiedDeclaration, TagInUnderspecifiedDeclaration,
                 RestrictedObject, BlockExternInitializer);
}

TEST_CASE("C parser reads an underspecified initializer before declaring its identifier",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int c[2] = {sizeof c}; constexpr int sa[2] = {sizeof sa};\n"
                                      "constexpr int tb[1] = {sizeof(struct T { int x; })};\n");
  // Only 'c' is appended; 'sa' and 'tb' fail before their declarations. An ordinary 'c' is in scope in its own
  // initializer.
  CHECK(unit.declarations.size() == 1);
  check_messages(ctx, to_string(AppearsInOwnInitializer, "sa"), TagInUnderspecifiedDeclaration);
}

TEST_CASE("C parser requires a complete type for an object without linkage",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  // The type must be complete by the end of the declarator, or of the init-declarator if there is an initializer
  // (C23 6.7p8). 'extern' gives linkage, so 'c' is exempt.
  check_messages("struct S;\nvoid f(void) { int a[]; struct S s; static int b[]; extern int c[]; int d[] = {1}; }\n",
                 to_string(UnknownStorageSize, "a"), to_string(UnknownStorageSize, "s"),
                 to_string(UnknownStorageSize, "b"));
}

TEST_CASE("C parser reads braced initializers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  // The largest subscript sets the bound of an array of unknown size (C23 6.7.10p23). A subarray may omit its braces
  // (C23 6.7.10p21). Initialization continues after a designated subobject (C23 6.7.10p18), and a later initializer
  // overrides an earlier one for the same subobject (C23 6.7.10p20). A string literal initializes a character or wide
  // character array, and its terminating null initializes an element only if there is room (C23 6.7.10p15, p16).
  const auto unit = parse_source(
      ctx,
      "int a[] = {1, 2, 3,}; int m[2][2] = {1, 2, 3, 4}; int n[2][2] = {{1}, {3, 4}}; int w[][2] = {1, 2, 3};\n"
      "int s = {5}; int e[2] = {}; static int *p[] = {&s, a, 0};\n"
      "typedef int A[]; A t = {1}; A u = {1, 2}; extern int c[3]; int c[] = {1};\n"
      "static_assert(sizeof a == 3 * sizeof(int)); static_assert(sizeof w == 4 * sizeof(int));\n"
      "static_assert(sizeof u == 2 * sizeof(int)); static_assert(sizeof c == 3 * sizeof(int));\n"
      "void f(int v) { int b[] = {v, v + 1}; static_assert(sizeof b == 2 * sizeof(int));\n"
      "                char z[] = {\"ab\"[0]}; static_assert(sizeof z == 1); }\n"
      "int d[] = {1, [5] = 2, 3}; static_assert(sizeof d == 7 * sizeof(int)); int h[3] = {[2] = 1, [0] = 2};\n"
      "int g[2][2] = {[0][1] = 2, 3}; int o[2][2] = {[0] = {1, 2}, [0][1] = 3};\n"
      "int k[2][2] = {{1, 2}, 3, 4, [0] = 5};\n"
      "char s1[] = \"ab\"; char s2[2] = (\"ab\"); unsigned char s3[] = u8\"x\"; char s4[][3] = {\"ab\", \"cd\"};\n"
      "char s5[] = {\"ab\"}; char s6[2][3] = {\"ab\", [0][1] = 'x'};\n"
      "int s7[][2] = {L\"x\", L\"y\", [0][1] = 1}; static_assert(sizeof s7 == 4 * sizeof(int));\n"
      "static_assert(sizeof s1 == 3 && sizeof s4 == 6);\n"
      "struct P { int x, y; }; struct P p1 = {1}; union U { int i; char c; } un = {5}; struct P ps[] = {1, 2, 3};\n"
      "struct Q { int a; struct { int b; }; int : 3; int c; } rq = {1, 2, 3};\n"
      "struct N { struct P p; int z[2]; } rn = {1, 2, 3}; struct M { struct P p, r; } rm = {{1, 2}, {3}};\n"
      "static_assert(sizeof ps == 2 * sizeof(struct P));\n"
      "union UB { int : 3; int a; } ub = {7};\n"
      "struct P pd = {.y = 2, .x = 1}; struct P ps2[2] = {[1].y = 7};\n"
      "union V { int i; float f; } uv = {.i = 1, .f = 2};\n"
      "struct R { int a; struct { int b, b2; }; int c; } rr = {.b = 2, 3, 4};\n"
      "struct N nd = {.z[1] = 5, .p.y = 3};\n"
      "void fr(struct P fa) { struct P fb = fa; struct N fc = {fa, 4}; auto fd = fa; }\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto text_of = [&](std::string_view name) {
    const auto &declaration = find_declaration(ctx, unit, name);
    REQUIRE(declaration.initializer);
    return initializer_text(*declaration.initializer);
  };
  CHECK(text_of("a") == "{0:1,1:2,2:3}");
  CHECK(text_of("m") == "{0:{0:1,1:2},1:{0:3,1:4}}");
  CHECK(text_of("n") == "{0:{0:1},1:{0:3,1:4}}");
  CHECK(text_of("w") == "{0:{0:1,1:2},1:{0:3}}");
  CHECK(text_of("s") == "5");
  CHECK(text_of("e") == "{}");
  CHECK(text_of("p") == "{0:?,1:?,2:?}");
  CHECK(text_of("d") == "{0:1,5:2,6:3}");
  CHECK(text_of("h") == "{0:2,2:1}");
  CHECK(text_of("g") == "{0:{1:2},1:{0:3}}");
  CHECK(text_of("o") == "{0:{0:1,1:3}}");
  CHECK(text_of("k") == "{0:{0:5,1:2},1:{0:3,1:4}}");
  CHECK(text_of("s1") == R"("ab")");
  CHECK(text_of("s2") == R"("ab")");
  CHECK(text_of("s3") == R"("x")");
  CHECK(text_of("s4") == R"({0:"ab",1:"cd"})");
  CHECK(text_of("s5") == R"("ab")");
  CHECK(text_of("s6") == "{0:{0:97,1:?,2:0}}");
  CHECK(text_of("s7") == R"({0:{0:120,1:1},1:"y"})");
  // A member's index is its position in members(), counting an unnamed bit-field. A member without an initializer has
  // no element.
  CHECK(text_of("p1") == "{0:1}");
  CHECK(text_of("un") == "{0:5}");
  CHECK(text_of("ub") == "{1:7}");
  CHECK(text_of("ps") == "{0:{0:1,1:2},1:{0:3}}");
  CHECK(text_of("rq") == "{0:1,1:{0:2},3:3}");
  CHECK(text_of("rn") == "{0:{0:1,1:2},1:{0:3}}");
  CHECK(text_of("rm") == "{0:{0:1,1:2},1:{0:3}}");
  // Designators may name members in any order, reach a member of an anonymous structure, and mix '.' with '['. A
  // designated union member replaces an earlier one (C23 6.7.10p19, p20).
  CHECK(text_of("pd") == "{0:1,1:2}");
  CHECK(text_of("ps2") == "{1:{1:7}}");
  CHECK(text_of("uv") == "{1:?}");
  CHECK(text_of("rr") == "{1:{0:2,1:3},2:4}");
  CHECK(text_of("nd") == "{0:{1:3},1:{1:5}}");
  // An automatic structure takes an expression of compatible type whole (C23 6.7.10p14), either as a
  // declaration's initializer or as a list element.
  const auto &body = find_declaration(ctx, unit, "fr").body;
  REQUIRE(body);
  const auto local = [&](std::size_t index) -> const Declaration & {
    return declarations_in(body->statements[index]).front();
  };
  CHECK(initializer_text(*local(0).initializer) == "?");
  CHECK(initializer_text(*local(1).initializer) == "{0:?,1:{0:4}}");
  CHECK(local(2).type == find_declaration(ctx, unit, "p1").type);
}

TEST_CASE("C parser diagnoses invalid braced initializers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  check_messages("int x[2] = {1, 2, 3}; int y = {1, 2}; int yy = {{1}}; int nl[] = {};\n"
                 "static int q; static int sq[] = {q}; int *ip[] = {1}; int mb[] = {1 2};\n"
                 "struct P { int x, y; } p1; struct P bad = {1, 2, 3}; union U { int i; } ue = {1, 2};\n"
                 "struct F { int n; int d[]; } fl = {1, {2}}; struct Inc inc = {1};\n"
                 "static struct P sp = p1; void fw(struct P a) { struct P w[1] = {a, [0] = 1}; }\n"
                 "struct P be = {.w = 1}; struct P bq[2] = {[1].y = 7, 8}; int sd = {.x = 1};\n"
                 "int d[3] = {.m = 2}; int big[][0x20000000] = {{1}, {1}};\n"
                 "int de[2] = {[2] = 1}; int dn[] = {[-1] = 1}; int dc[] = {[q] = 1}; int ds = {[0] = 1};\n"
                 "int dq[] = {[0] 1}; int dr[] = {[0 ... 1] = 2}; int dh[] = {[0xffffffff] = 1};\n"
                 "char v1[1] = \"ab\"; int v2[] = \"x\"; char v3[] = L\"x\"; int v4[] = u\"x\";\n"
                 "short v5[] = u\"x\"; int v6[2] = x; char v7[] = {\"ab\", \"cd\"};\n",
                 to_string(ExcessInitializers, "array"), to_string(ExcessInitializers, "scalar"),
                 TooManyBracesAroundScalar, InvalidArrayBound, NotConstantInitializer, InvalidAssignment,
                 ExpectedRightBrace, to_string(ExcessInitializers, "struct"), to_string(ExcessInitializers, "union"),
                 FlexibleArrayInitialization, to_string(UnknownStorageSize, "inc"), NotConstantInitializer,
                 UnsupportedInitializer, to_string(UnknownMember, "w"), to_string(ExcessInitializers, "array"),
                 MemberNotInRecord, MemberNotInRecord, ArrayTooLarge, ArrayDesignatorTooLarge, ArrayDesignatorNegative,
                 NotConstant, DesignatorForScalar, ExpectedEqualOrDesignator, UnsupportedInitializer, ArrayTooLarge,
                 InitializerStringTooLong, NarrowStringIntoWideChar, WideStringIntoChar,
                 IncompatibleWideStringIntoWideChar, ArrayInitializerNotList, ArrayInitializerNotList,
                 to_string(ExcessInitializers, "array"));

  CompileOptions options;
  options.std = LangStandard::C17;
  CompileContext c17_ctx(rv32_data_layout(), options);
  parse_source(c17_ctx, "int z[1] = {};");
  check_messages(c17_ctx, EmptyInitializerRequiresC23);
}

TEST_CASE("C parser reads #embed in initializers and expressions",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  ctx.vfs().add_file("/r.bin", "ABCDEF");
  const auto unit = parse_source(
      ctx, "unsigned char em[] = {\n#embed \"/r.bin\"\n}; int en[] = {9,\n#embed \"/r.bin\" limit(2) suffix(, 7)\n};\n"
           "int ec[] = {\n#embed \"/r.bin\"\n, [2] = 0};\n"
           "struct Em { int x; char y[2]; } es = {\n#embed \"/r.bin\" limit(3)\n};\n"
           "int et = {\n#embed \"/r.bin\" limit(1)\n}; bool bb[] = {\n#embed \"/r.bin\" limit(2)\n};\n"
           "constexpr unsigned char cu[] = {\n#embed \"/r.bin\"\n};\n"
           "static_assert(sizeof em == 6 && sizeof en == 4 * sizeof(int) && sizeof ec == 6 * sizeof(int));\n"
           "static_assert(sizeof bb == 2);\n"
           "unsigned comma = sizeof(\n#embed \"/r.bin\"\n); int fn(int, int);\n"
           "unsigned call = sizeof(fn(\n#embed \"/r.bin\" limit(2)\n));\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto text_of = [&](std::string_view name) {
    return initializer_text(*find_declaration(ctx, unit, name).initializer);
  };
  // An #embed resource stands for one integer constant per byte (C23 6.10.3.1p6, p7). An integer array holds its bytes
  // as one element until a designator splits it. A scalar takes the first byte, and the next member takes the
  // following bytes.
  CHECK(text_of("em") == "{0:<ABCDEF>}");
  CHECK(text_of("en") == "{0:9,1:<AB>,3:7}");
  CHECK(text_of("ec") == "{0:<AB>,2:0,3:<DEF>}");
  CHECK(text_of("es") == "{0:65,1:{0:<BC>}}");
  CHECK(text_of("et") == "65");
  CHECK(text_of("cu") == "{0:<ABCDEF>}");
  // In an expression, each constant is an operand of a comma or an argument of a call.
  const auto &comma = std::get<CommaExpression>(sizeof_operand_of(find_declaration(ctx, unit, "comma")).node);
  CHECK(std::get<IntegerConstant>(comma.rhs->node).value == 'F');
  const auto &call = std::get<CallExpression>(sizeof_operand_of(find_declaration(ctx, unit, "call")).node);
  REQUIRE(call.arguments.size() == 2);
  CHECK(std::get<IntegerConstant>(call.arguments[1]->node).value == 'B');
}

TEST_CASE("C parser diagnoses invalid #embed initializers",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext bad_ctx(rv32_data_layout());
  bad_ctx.vfs().add_file("/r.bin", "ABCDEF");
  bad_ctx.vfs().add_file("/s.bin", std::string("A\x80", 2));
  parse_source(bad_ctx, "int ex[2] = {\n#embed \"/r.bin\" limit(3)\n};\n"
                        "constexpr signed char cs[] = {\n#embed \"/s.bin\"\n};\n");
  check_messages(bad_ctx, to_string(ExcessInitializers, "array"), ConstexprNotRepresentable);
}

TEST_CASE("C parser checks scalar declaration constraints in the selected standard",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  SECTION("C89 permits an omitted type and rejects long long and bracket keywords") {
    CompileOptions options;
    options.std = LangStandard::C89;
    CompileContext ctx(pep10_data_layout(), options);
    const auto unit = parse_source(ctx, "static legacy; long long later; long double long conflict; int bad[static 2];"
                                        "static __inline void quick(void); void f(void) { auto omitted; }");
    REQUIRE(unit.declarations.size() == 3);
    const auto &local = declarations_in(unit.declarations.back().body->statements.front()).front();
    CHECK(local.type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
    CHECK(unit.declarations.front().type.type == TypeRef{ctx.builtin_types().get(IntKind::Int)});
    CHECK(unit.declarations.front().storage == StorageClass::Static);
    check_messages(ctx, LongLongRequiresC99, ConflictingTypes, BracketKeywordRequiresC99);
  }
  SECTION("C99 rejects an omitted type, a restrict int, a void object and a repeated typedef") {
    CompileOptions options;
    options.std = LangStandard::C99;
    CompileContext ctx(rv32_data_layout(), options);
    const auto unit = parse_source(
        ctx, "static legacy; int restrict bad; void nothing; long signed long int good;"
             "typedef int T; typedef int T; int old(), none(void); void dots(...);"
             "extern const int arr[]; const int arr[2]; int part(); int part(int); _Static_assert(1); _BitInt(3) wide;"
             "_Thread_local int late; __thread int gnu; _Noreturn void stop(void);");
    REQUIRE(unit.declarations.size() == 10);
    CHECK(find_declaration(ctx, unit, "gnu").duration == StorageDuration::Thread);
    CHECK(cast_as<FunctionType>(unit.declarations[1].type.type).prototype == Prototype::None);
    CHECK(cast_as<FunctionType>(unit.declarations[2].type.type).prototype == Prototype::Fixed);
    CHECK(unit.declarations.front().type.type == TypeRef{ctx.builtin_types().get(IntKind::LLong)});
    check_messages(ctx, ExpectedType, RestrictedObject, VoidObject, to_string(TypedefRedefinitionRequiresC11, "T"),
                   ExpectedSpecifier, StaticAssertWithoutMessageRequiresC23, BitIntRequiresC23);
    CHECK(std::next(ctx.diagnostics().begin(), 2)->first.span.lower() == support::Location(0, 38));
  }
}

TEST_CASE("C parser yields pending declarators before pulling more input",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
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
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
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
