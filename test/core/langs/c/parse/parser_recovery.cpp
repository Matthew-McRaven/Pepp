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
#include <string>
#include <utility>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser resumes after malformed declarators", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "int partial, ; int missing\nconst unsigned good;\n"
                                      "int (*p int a[3][] int b[2 int *_Atomic const q;\n"
                                      "int qa, qb qc; unsigned use = sizeof qa; int tail =");
  // The parser keeps each declarator whose name it read before an error (e.g., partial, missing, qb, tail).
  REQUIRE(unit.declarations.size() == 7);
  CHECK(ctx.idents().text(unit.declarations[0].name) == "partial");
  CHECK(ctx.idents().text(unit.declarations[1].name) == "missing");
  const auto &good = unit.declarations[2];
  CHECK(ctx.idents().text(good.name) == "good");
  CHECK(good.type.type == TypeRef{ctx.builtin_types().get(IntKind::UInt)});
  CHECK(good.type.qualifiers.is_const);
  using enum ParseErrorCode;
  const std::array messages{
      to_string(ExpectedName),      to_string(ExpectedSemicolon),    to_string(ExpectedRightParen),
      to_string(IncompleteElement), to_string(ExpectedRightBracket), to_string(UnsupportedSpecifier),
      to_string(ExpectedSemicolon), to_string(ExpectedExpression),
  };
  check_messages(ctx, messages);
  // A name declared before an error stays in scope, so `qa` resolves in a later initializer.
  const auto &use = unit.declarations[5].initializer;
  REQUIRE(use);
  const auto &read = *std::get<SizeQueryExpression>(std::get<Expression>(*use).node).operand;
  CHECK(std::get<IdentifierReference>(read.node).name == unit.declarations[3].name);
}

TEST_CASE("C parser resumes after a bad member", "[scope:core][scope:core.langs][kind:int][arch:*]") {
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
  using enum ParseErrorCode;
  const std::array messages{to_string(IncompleteMember, "v"), to_string(ExpectedRightParen),
                            to_string(ExpectedSemicolon), to_string(NotConstant),
                            to_string(EnumeratorTooLarge, "wide")};
  check_messages(ctx, messages);
}

TEST_CASE("C parser reports missing syntax after the last token", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "#define DECL(n) int n\nDECL(value)\n");
  REQUIRE(unit.declarations.size() == 1);
  CHECK(ctx.idents().text(unit.declarations.front().name) == "value");
  REQUIRE(ctx.diagnostics().count() == 1);
  const auto &[site, diagnostic] = *ctx.diagnostics().begin();
  const auto file = ctx.sources().find("main.c");
  CHECK(diagnostic.message == "expected ';'");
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
  CompileContext ctx(rv32_data_layout());
  std::string input;
  std::string expected_message;
  std::optional<u32> invocation_row;
  // Each section that expects two declarations declares `lost` before the error.
  std::size_t expected_count = 1;

  SECTION("missing identifier before semicolon") {
    input = "int (*; int good;";
    expected_message = "expected identifier";
  }
  SECTION("keyword cannot name an object") {
    input = "int while; int good;";
    expected_message = "expected identifier";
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
    expected_message = "expected ';'";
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
  SECTION("enum type specifier ends before a declarator") {
    input = "enum E : int *const p; int good;";
    expected_message = to_string(ParseErrorCode::EnumBaseInTypeSpecifier);
  }
  SECTION("typedef name is in scope before its semicolon") {
    input = "typedef int T, ; T good;";
    expected_message = to_string(ParseErrorCode::ExpectedName);
  }
  SECTION("number substituted for a name") {
    input = "#define DECL(n) int n;\nDECL(123)\nint good;\n";
    expected_message = "expected identifier";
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
  SECTION("braced initializer does not end the declaration") {
    input = "int lost[1] = {1, 2}; int good;";
    expected_message = to_string(ParseErrorCode::ExcessInitializers, "array");
    expected_count = 2;
  }
  SECTION("compound literal does not start a function body") {
    input = "int lost = nope + (int){1} + 1; int good;";
    expected_message = to_string(ParseErrorCode::UnknownIdentifier, "nope");
    expected_count = 2;
  }
  SECTION("function body ends the declaration") {
    input = "typedef int T; int lost(void) { return; int hidden; } T good;";
    expected_message = to_string(ParseErrorCode::ReturnMissingExpression);
    expected_count = 2;
  }
  SECTION("function body after ']' ends the declaration") {
    input = "typedef int T; struct S; int (*lost(struct S s))[3] { return 0; } T good;";
    expected_message = to_string(ParseErrorCode::IncompleteParameter);
    expected_count = 2;
  }
  SECTION("';' ends a declaration with an unclosed '[' after ')'") {
    input = "int (*lost(void))[nope + 1; int good;";
    expected_message = to_string(ParseErrorCode::UnknownIdentifier, "nope");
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
