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
#include <utility>
#include <variant>
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

TranslationUnit parse_source(CompileContext &ctx, std::string source) {
  Preprocessor pp(ctx);
  REQUIRE(pp.open_string("main.c", std::move(source)));
  return Parser(ctx, pp).parse_translation_unit();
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
    CHECK(first.type == ctx.builtin_types().get(IntKind::Int));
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

TEST_CASE("C parser reports missing syntax at the last spelling", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32());
  const auto unit = parse_source(ctx, "#define DECL(n) int n\nDECL(value)\n");
  CHECK(unit.declarations.empty());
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

  SECTION("missing identifier before semicolon") {
    input = "int ; int good;";
    expected_message = "expected identifier in declaration";
  }
  SECTION("keyword cannot name an object") {
    input = "int while; int good;";
    expected_message = "expected identifier in declaration";
  }
  SECTION("nested semicolon and int do not restart an external declaration") {
    input = "int (int hidden;); int good;";
    expected_message = "expected identifier in declaration";
  }
  SECTION("missing semicolon before the next declaration") {
    input = "int lost int good;";
    expected_message = "expected ';' after declaration";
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
  SECTION("failed token paste keeps its diagnostic through rescan") {
    input = "#define DECL(n) int n ## +;\n#define NAME 123\nDECL(NAME)\nint good;\n";
    expected_message = to_string(PPBinaryError::InvalidPaste, "NAME", "+");
    invocation_row = 2;
  }

  const auto unit = parse_source(ctx, std::move(input));
  REQUIRE(unit.declarations.size() == 1);
  CHECK(ctx.idents().text(unit.declarations.front().name) == "good");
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
