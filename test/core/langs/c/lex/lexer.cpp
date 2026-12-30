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

#include "core/langs/c/lex/lexer.hpp"
#include <catch/catch.hpp>
#include <span>
#include <string>
#include <vector>
#include "lex_all.hpp"

namespace {
using namespace pepp::tc::c;

// Returns the tokens of a text, ending in Eof.
std::vector<Token> tokenize(CompileContext &ctx, Lexer &lexer, std::string_view text) {
  lexer.open(text, ctx.long_arena());
  // Cap the tokens so that a lexer that never reaches Eof fails.
  auto tokens = lex_all(lexer, text.size() + 2);
  REQUIRE(tokens.back().is_eof());
  return tokens;
}

// Returns the token's text, prefixed by '^' at the start of a line and then by ' ' after white space.
std::string with_leading_flags(const Token &token) {
  return (token.at_bol() ? "^" : "") + std::string(token.has_space() ? " " : "") + std::string(token.text);
}
} // namespace

TEST_CASE("C lexer tokens, splicing, and spacing",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using pepp::tc::lex::TokenCategory;
  using pepp::tc::support::Location;
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using namespace std::string_literals;

  SECTION("a text lexes into tokens without diagnostics") {
    struct Case {
      std::string text;
      std::vector<std::string> tokens;
      LangStandard standard = LangStandard::C23;
    };
    const Case cases[] = {
        {"", {}},
        {"x+++1e+2+3;",
         {"Identifier(x)", "Punctuator(++)", "Punctuator(+)", "PPNumber(1e+2)", "Punctuator(+)", "PPNumber(3)",
          "Punctuator(;)"}},
        {"<<=>>=...::.", {"Punctuator(<<=)", "Punctuator(>>=)", "Punctuator(...)", "Punctuator(::)", "Punctuator(.)"}},
        {"\"a\nnext", {"Invalid(\"a)", "Identifier(next)"}},
        // No diagnostic yet, since the token may sit in a skipped #if group.
        {"'\\x' next", {"Invalid('\\x')", "Identifier(next)"}},
        {"1\0b\0"s, {"PPNumber(1)", "Invalid(\0)"s, "Identifier(b)", "Invalid(\0)"s}},
        {"u8'x' u8\"x\"", {"Identifier(u8)", "CharacterConstant('x')", "StringLiteral(u8\"x\")"}, LangStandard::C17},
        {"<: @ \\ ", {"Punctuator(<)", "Punctuator(:)", "Invalid(@)", "Invalid(\\)"}, LangStandard::C89},
    };
    for (const auto &[text, expected, standard] : cases) {
      CAPTURE(text);
      CompileContext ctx(rv32_data_layout(), {.std = standard});
      Lexer lexer(ctx);
      std::vector<std::string> tokens;
      for (const auto &token : tokenize(ctx, lexer, text))
        if (!token.is_eof()) tokens.push_back(token_repr(token));
      CHECK(tokens == expected);
      CHECK_FALSE(lexer.input_remains());
      CHECK_FALSE(ctx.has_errors());
    }
  }

  SECTION("a digraph lexes as its primary punctuator") {
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    const auto tokens = tokenize(ctx, lexer, "<: :> <% %> %: %:%:");
    std::vector<Punct> puncts;
    for (const auto &token : std::span(tokens).first(tokens.size() - 1)) puncts.push_back(token.punct());
    using enum Punct;
    CHECK(puncts == std::vector<Punct>{LBrack, RBrack, LBrace, RBrace, Hash, Hash2});
  }

  SECTION("comments and splices set the next token's flags and the Eof location") {
    struct Case {
      std::string_view text;
      std::vector<std::string> tokens;
      Location eof;
    };
    const Case cases[] = {
        {"int /* c */ x\\\n+1;\n// line\nreturn x;\n",
         {"^int", " x", "+", "1", ";", "^return", " x", ";", "^"},
         Location(4, 0)},
        {"x/**//**/\v\fy/*\n*/#// discard\\\ncontinued\n#\n", {"^x", " y", " #", "^#", "^"}, Location(4, 0)},
        {" u'a\nnext\n", {"^ u'a", "^next", "^"}, Location(2, 0)},
    };
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    for (const auto &[text, expected, eof] : cases) {
      CAPTURE(text);
      const auto tokens = tokenize(ctx, lexer, text);
      std::vector<std::string> flagged;
      for (const auto &token : tokens) flagged.push_back(with_leading_flags(token));
      CHECK(flagged == expected);
      CHECK(tokens.back().location.span.lower() == eof);
    }
  }

  SECTION("a prefix needs a quote to start a string literal or character constant, and an invalid token carries its "
          "error") {
    using enum TokenCategory;
    using enum LiteralEncoding;
    using enum LexError;
    struct Case {
      std::string_view text;
      TokenCategory category;
      LiteralEncoding encoding = None;
      LexError error = StrayCharacter;
    };
    constexpr Case cases[] = {
        {"u8", Identifier},
        {"u8name", Identifier},
        {"Lvalue", Identifier},
        {"\"x\"", StringLiteral},
        {"u8\"x\"", StringLiteral, Utf8},
        {"u\"x\"", StringLiteral, Utf16},
        {"U\"x\"", StringLiteral, Utf32},
        {"L\"x\"", StringLiteral, Wide},
        {"u8'x'", CharacterConstant, Utf8},
        {"\"", Invalid, None, UnterminatedString},
        {"'", Invalid, None, EmptyChar},
        {"u'a", Invalid, None, UnterminatedChar},
        {"u\"\\x10000\"", Invalid, None, InvalidString},
        {"@", Invalid, None, StrayCharacter},
        // U+2192 is neither XID_Start nor XID_Continue.
        {"\xE2\x86\x92x", Invalid, None, InvalidIdentifier},
    };
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    for (const auto &[text, category, encoding, error] : cases) {
      CAPTURE(text);
      const auto tokens = tokenize(ctx, lexer, text);
      REQUIRE(tokens.size() == 2);
      const auto &token = tokens.front();
      CHECK(token.category == category);
      CHECK(token.text == text);
      if (category == StringLiteral || category == CharacterConstant) CHECK(token.encoding() == encoding);
      if (category == Invalid) CHECK(token.lex_error() == error);
    }
  }

  SECTION("interns a UCN as UTF-8 and accepts an over-long identifier") {
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    auto toks = tokenize(ctx, lexer, "foo\\u03B1 foo\xCE\xB1\n");
    REQUIRE(!ctx.has_errors());
    REQUIRE(toks.size() == 3);
    CHECK(toks[0].category == TokenCategory::Identifier);
    CHECK(toks[0].text == "foo\\u03B1");
    CHECK(toks[1].category == TokenCategory::Identifier);
    CHECK(toks[1].text == "foo\xCE\xB1");
    CHECK(toks[0].ident_id() == toks[1].ident_id());
    CHECK(ctx.idents().text(toks[0].ident_id()) == "foo\xCE\xB1");

    const std::string name(70000, 'a');
    CHECK(ctx.idents().text(tokenize(ctx, lexer, name)[0].ident_id()) == name);
  }

  SECTION("reports unterminated comments and marks unterminated strings invalid") {
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    const auto toks = tokenize(ctx, lexer, "x\\\n \t/* open\nend");
    REQUIRE(toks.size() == 2);
    CHECK(toks[0].text == "x");
    CHECK(toks[1].at_bol());
    CHECK(toks[1].has_space());
    REQUIRE(ctx.diagnostics().count() == 1);
    const auto diagnostic = ctx.diagnostics().begin();
    CHECK(diagnostic->first.span.lower() == Location(1, 2));
    CHECK(diagnostic->first.span.upper() == Location(2, 4));
    CHECK(diagnostic->second.message == "unterminated block comment");
    CHECK(lexer.cursor().location() == Location(2, 0));

    const auto *eof = lexer.next_token();
    CHECK(eof->is_eof());
    CHECK(eof->at_bol());
    CHECK(!eof->has_space());
    CHECK(eof->location.span.lower() == toks[1].location.span.lower());
    CHECK(lexer.cursor().select().empty());
    CHECK(ctx.diagnostics().count() == 1);
  }

  SECTION("strict modes warn of a form feed or vertical tab within a directive") {
    for (const bool gnu_mode : {false, true}) {
      CAPTURE(gnu_mode);
      CompileContext ctx(rv32_data_layout(), {.gnu_mode = gnu_mode});
      Lexer lexer(ctx);
      tokenize(ctx, lexer, "\f#\fdefine X /*\v*/ 1\n\vx\fy\n");
      REQUIRE(ctx.diagnostics().count() == (gnu_mode ? 0 : 1));
      if (gnu_mode) continue;
      const auto diagnostic = ctx.diagnostics().begin();
      CHECK(diagnostic->first.span.lower() == Location(0, 2));
      CHECK(diagnostic->second.message == "form feed in preprocessing directive");
    }
  }

  SECTION("a token spanning a splice keeps its spelling and physical endpoints") {
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    const auto file = ctx.sources().find_or_add("spliced.c");
    REQUIRE(ctx.sources().set_contents(file, "\\\nab\\\nc\n"));
    lexer.open(file);
    const auto &token = *lexer.next_token();
    CHECK(token.text == "abc");
    CHECK(token.location.file == file);
    CHECK(token.location.span.lower() == Location(1, 0));
    CHECK(token.location.span.upper() == Location(2, 1));
    CHECK(lexer.cursor().location() == Location(0, 3));
    CHECK(lexer.view({Location(0, 0), Location(0, 3)}) == token.text);

    const auto &eof = *lexer.next_token();
    REQUIRE(eof.is_eof());
    CHECK(eof.text.empty());
    CHECK(eof.location.file == file);
    CHECK(eof.location.span.lower() == Location(3, 0));
    CHECK(eof.location.span.upper() == Location(3, 0));

    lexer.open("generated", ctx.short_arena());
    const auto &generated = *lexer.next_token();
    CHECK(generated.text == "generated");
    CHECK_FALSE(generated.location.file);
  }

  SECTION("resuming and reopening select only the next token") {
    CompileContext ctx(rv32_data_layout());
    Lexer lexer(ctx);
    lexer.open("\n a cd e\n", ctx.long_arena());
    const auto *first = lexer.next_token();
    CHECK(lexer.input_remains());
    CHECK(first->at_bol());
    CHECK(first->has_space());
    CHECK(lexer.cursor().location() == Location(1, 2));
    CHECK(lexer.cursor().select().empty());

    auto cursor = lexer.cursor();
    cursor.advance(2);
    lexer.resume_at(cursor);
    CHECK(lexer.next_token()->text == "d");

    const auto second = tokenize(ctx, lexer, "b\n");
    REQUIRE(second.size() == 2);
    CHECK(first->text == "a");
    CHECK(second[0].text == "b");
    CHECK(second[0].at_bol());
    CHECK(!second[0].has_space());
    CHECK(lexer.cursor().location() == Location(1, 0));
  }
}
