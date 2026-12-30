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
#include <optional>
#include <string>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser resumes after malformed declarators",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int partial, ; int missing\nconst unsigned good;\n"
                                      "int (*p int a[3][] int b[2 int *_Atomic const q;\n"
                                      "int qa, qb qc; unsigned use = sizeof qa; int tail =");
  // The parser keeps each object whose declarator is valid (e.g., partial, missing, qb, tail).
  REQUIRE(unit.declarations.size() == 7);
  CHECK(ctx.idents().text(unit.declarations[0].name) == "partial");
  CHECK(ctx.idents().text(unit.declarations[1].name) == "missing");
  const auto &good = unit.declarations[2];
  CHECK(ctx.idents().text(good.name) == "good");
  CHECK(good.type.type == TypeRef{ctx.builtin_types().get(IntKind::UInt)});
  CHECK(good.type.qualifiers.is_const);
  check_messages(ctx, ExpectedName, ExpectedSemicolon, ExpectedRightParen, IncompleteElement, ExpectedRightBracket,
                 UnsupportedSpecifier, ExpectedSemicolon, ExpectedExpression);
  // A name declared before an error stays in scope, so `qa` resolves in a later initializer.
  const auto &use = unit.declarations[5].initializer;
  REQUIRE(use);
  const auto &read = *std::get<SizeofAlignofExpression>(std::get<Expression>(*use).node).operand;
  CHECK(std::get<IdentifierReference>(read.node).name == unit.declarations[3].name);
}

TEST_CASE("C parser resumes after a bad member",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // Recovery skips from a bad member or enumerator through the ';' after the closing '}'.
  const auto unit = parse_source(ctx, "struct S { void v; int x; } const lost; int good;\n"
                                      "struct T { int (y; } t; int kept;\n"
                                      "typedef struct { int a int b; } U; int last;\n"
                                      "enum { bad = 1.5, rest } gone; int after;\n"
                                      "enum F : short { wide = 70000 } wider; int fifth;\n");
  REQUIRE(unit.declarations.size() == 5);
  CHECK(ctx.idents().text(unit.declarations[0].name) == "good");
  CHECK(ctx.idents().text(unit.declarations[1].name) == "kept");
  CHECK(ctx.idents().text(unit.declarations[2].name) == "last");
  CHECK(ctx.idents().text(unit.declarations[3].name) == "after");
  CHECK(ctx.idents().text(unit.declarations[4].name) == "fifth");
  check_messages(ctx, to_string(IncompleteMember, "v"), ExpectedRightParen, ExpectedSemicolon, NotConstant,
                 to_string(EnumeratorTooLarge, "wide"));
}

TEST_CASE("C parser reports missing syntax after the last token",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "#define DECL(n) int n\nDECL(value)\n");
  REQUIRE(unit.declarations.size() == 1);
  CHECK(ctx.idents().text(unit.declarations.front().name) == "value");
  check_messages(ctx, ExpectedSemicolon);
  const auto &[site, diagnostic] = *ctx.diagnostics().begin();
  const auto file = ctx.sources().find("main.c");
  CHECK(site.file == file);
  CHECK(site.span.lower() == support::Location(1, 10));
  CHECK(site.span.upper() == site.span.lower());
  REQUIRE(diagnostic.notes.size() == 2);
  CHECK(diagnostic.notes[0].where.file == file);
  CHECK(diagnostic.notes[0].where.span.lower() == support::Location(0, 20));
  CHECK(diagnostic.notes[1].where.span.lower() == support::Location(1, 0));
}

namespace {

// A source with one malformed declaration, followed by a well-formed declaration of `good`.
struct MalformedDeclaration {
  std::string rule;
  std::string source;
  ExpectedMessage message;
  // Two if the declarator of `lost` is valid, since the parser then keeps its declaration.
  std::size_t declaration_count = 1;
  // The row of the DECL invocation, set if the error lies in the macro argument.
  std::optional<u32> invocation_row = std::nullopt;
};

const MalformedDeclaration malformed_declarations[] = {
    {"missing identifier before semicolon", "int (*; int good;", ExpectedName},
    {"keyword cannot name an object", "int while; int good;", ExpectedName},
    {"nested semicolon and int do not restart an external declaration", "int (int hidden;); int good;", ExpectedName},
    {"keyword of an unsupported type", "_Complex double lost; int good;", UnsupportedSpecifier},
    {"unclosed parenthesis does not hide the next declaration", "int (int lost;\nint good;", ExpectedName},
    {"missing closer is skipped once with its parenthesis", "int (*lost int x); int good;", ExpectedRightParen},
    {"missing semicolon before the next declaration", "int lost int good;", ExpectedSemicolon, 2},
    {"missing semicolon before a typedef name", "typedef int T; int lost T good;", ExpectedSemicolon, 2},
    {"qualifier and typedef name after '*' do not restart a declaration", "typedef int T; int lost *const T; int good;",
     ExpectedSemicolon, 2},
    {"enum type specifier ends before a declarator", "enum E : int *const p; int good;", EnumBaseInTypeSpecifier},
    {"typedef name is in scope before its semicolon", "typedef int T, ; T good;", ExpectedName},
    {"number substituted for a name", "#define DECL(n) int n;\nDECL(123)\nint good;\n", ExpectedName, 1, 1},
    {"invalid token substituted for a name", "#define DECL(n) int n;\nDECL(@)\nint good;\n",
     to_string(LexError::StrayCharacter, "@"), 1, 1},
    {"preprocessing already diagnosed the token", "int _Pragma; int good;", to_string(PPNullaryError::PragmaOperand)},
    {"missing expression leaves the semicolon for recovery", "int lost = ; int good;", ExpectedExpression, 2},
    {"keyword in place of an expression", "int lost = while; int good;", ExpectedExpression, 2},
    {"preprocessing already diagnosed the expression token", "int lost = _Pragma; int good;",
     to_string(PPNullaryError::PragmaOperand), 2},
    {"braced initializer does not end the declaration", "int lost[1] = {1, 2}; int good;",
     to_string(ExcessInitializers, "array"), 2},
    {"compound literal does not start a function body", "int lost = nope + (int){1} + 1; int good;",
     to_string(UnknownIdentifier, "nope"), 2},
    {"function body ends the declaration", "typedef int T; int lost(void) { return; int hidden; } T good;",
     ReturnMissingExpression, 2},
    {"function body after ']' ends the declaration",
     "typedef int T; struct S; int (*lost(struct S s))[3] { return 0; } T good;", IncompleteParameter, 2},
    {"';' ends a declaration with an unclosed '[' after ')'", "int (*lost(void))[nope + 1; int good;",
     to_string(UnknownIdentifier, "nope")},
    {"failed token paste keeps its diagnostic through rescan",
     "#define DECL(n) int n ## +;\n#define NAME 123\nDECL(NAME)\nint good;\n",
     to_string(PPBinaryError::InvalidPaste, "NAME", "+"), 1, 2},
};

} // namespace

TEST_CASE("C parser reports a malformed declaration once and resumes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  for (const auto &[rule, source, message, declaration_count, invocation_row] : malformed_declarations) {
    DYNAMIC_SECTION(rule) {
      CompileContext ctx(rv32_data_layout());
      const auto unit = parse_source(ctx, source);
      REQUIRE(unit.declarations.size() == declaration_count);
      CHECK(ctx.idents().text(unit.declarations.back().name) == "good");
      if (declaration_count == 2) CHECK(ctx.idents().text(unit.declarations.front().name) == "lost");
      check_messages(ctx, message);
      const auto &[site, diagnostic] = *ctx.diagnostics().begin();
      CHECK(diagnostic.severity == Severity::Error);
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
  }
}
