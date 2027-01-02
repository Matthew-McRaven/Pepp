
/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb_pep/lexer.hpp"
#include <catch.hpp>
#include <memory>
#include <string>
#include <vector>
#include "core/langs/asmb/parse/lexer.hpp"
#include "core/langs/asmb_riscv/lexer.hpp"
#include "core/langs/expr/parser.hpp"
#include "lex_all.hpp"

namespace {
using pepp::tc::asmb::Lexer;
using pepp::tc::asmb::LexerOptions;

// The token_repr() of each token up to and including Eof.
std::vector<std::string> reprs(std::string text, LexerOptions options) {
  Lexer lexer(pepp::tc::support::SeekableData(text), std::move(options));
  std::vector<std::string> ret;
  for (const auto &token : lex_all(lexer, 100)) ret.push_back(token_repr(token));
  REQUIRE(ret.size() < 100); // The lexer must advance past an invalid token.
  return ret;
}
} // namespace

TEST_CASE("Assembly lexer", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  const auto p10 = pepp::tc::asmb_pep::lexer_options();
  const auto rv = pepp::tc::asmb_riscv::lexer_options();
  SECTION("Whitespace, newlines, and punctuation") {
    CHECK(reprs("   \n  ", p10) == std::vector<std::string>{"Newline()", "Eof()"});
    CHECK(reprs("   ,\n,  ", p10) == std::vector<std::string>{"Punctuator(,)", "Newline()", "Punctuator(,)", "Eof()"});
    // Operators belong to the expression lexer.
    CHECK(reprs("   *\n&  ", p10) == std::vector<std::string>{"Invalid(*)", "Newline()", "Invalid(&)", "Eof()"});
    CHECK(reprs("+1 -", p10) == std::vector<std::string>{"Invalid(+)", "IntegerConstant(1)", "Invalid(-)", "Eof()"});
    CHECK(reprs("(,)", p10) == std::vector<std::string>{"Invalid(()", "Punctuator(,)", "Invalid())", "Eof()"});
    CHECK(reprs("(,)", rv) == std::vector<std::string>{"Punctuator(()", "Punctuator(,)", "Punctuator())", "Eof()"});
  }
  SECTION("Macro placeholders") {
    CHECK(reprs("\\@\\+\\()", p10) ==
          std::vector<std::string>{"MacroArgument(@)", "MacroArgument(+)", "MacroArgument(())", "Eof()"});
    CHECK(reprs("\\foo\\bar", p10) == std::vector<std::string>{"MacroArgument(foo)", "MacroArgument(bar)", "Eof()"});
    CHECK(reprs("\\", p10) == std::vector<std::string>{"Invalid(\\)", "Eof()"});
  }
  SECTION("Comment") {
    CHECK(reprs(" ;Comment here\n", p10) == std::vector<std::string>{"Comment(Comment here)", "Newline()", "Eof()"});
    CHECK(reprs(" #Comment here\n", rv) == std::vector<std::string>{"Comment(Comment here)", "Newline()", "Eof()"});
    CHECK(reprs(" ;a\rb\r\n", p10) == std::vector<std::string>{"Comment(a\rb)", "Newline()", "Eof()"});
  }
  SECTION("Identifiers") {
    CHECK(reprs("a bCd b0 b9 a_word ", p10) == std::vector<std::string>{"Identifier(a)", "Identifier(bCd)",
                                                                        "Identifier(b0)", "Identifier(b9)",
                                                                        "Identifier(a_word)", "Eof()"});
    CHECK(reprs("a b.C.d b.0 b.9 a_w.ord ", rv) == std::vector<std::string>{"Identifier(a)", "Identifier(b.C.d)",
                                                                            "Identifier(b.0)", "Identifier(b.9)",
                                                                            "Identifier(a_w.ord)", "Eof()"});
    // Macro invocations.
    CHECK(reprs("@a @bCd @b0 @b9 @a_word", p10) == std::vector<std::string>{"Identifier(@a)", "Identifier(@bCd)",
                                                                            "Identifier(@b0)", "Identifier(@b9)",
                                                                            "Identifier(@a_word)", "Eof()"});
    CHECK(reprs("@a:", p10) == std::vector<std::string>{"Identifier(@a)", "Invalid(:)", "Eof()"});
  }
  SECTION("Symbols") {
    CHECK(reprs("a: bCd: b0: b9: a_word:", p10) ==
          std::vector<std::string>{"SymbolDeclaration(a)", "SymbolDeclaration(bCd)", "SymbolDeclaration(b0)",
                                   "SymbolDeclaration(b9)", "SymbolDeclaration(a_word)", "Eof()"});
    // Only ".L" followed by a colon is a local symbol. .local still parses as a directive.
    CHECK(reprs(".Lloop: .L1: .local", rv) ==
          std::vector<std::string>{"SymbolDeclaration(.Lloop)", "SymbolDeclaration(.L1)", "Directive(local)", "Eof()"});
    CHECK(reprs(".Lloop", p10) == std::vector<std::string>{"Directive(Lloop)", "Eof()"});
  }
  SECTION("Integers") {
    CHECK(reprs("0 00 000 10 65537", p10) == std::vector<std::string>{"IntegerConstant(0)", "IntegerConstant(0)",
                                                                      "IntegerConstant(0)", "IntegerConstant(10)",
                                                                      "IntegerConstant(65537)", "Eof()"});
    CHECK(reprs("0x0 0x00 0x000 0x10 0x10000", p10) ==
          std::vector<std::string>{"IntegerConstant(0x0)", "IntegerConstant(0x0)", "IntegerConstant(0x0)",
                                   "IntegerConstant(0x10)", "IntegerConstant(0x10000)", "Eof()"});
    CHECK(reprs("0x", p10) == std::vector<std::string>{"Invalid(0x)", "Eof()"});
    // Literals past 64 bits saturate rather than becoming 0.
    CHECK(reprs("18446744073709551616 0x10000000000000000", p10) ==
          std::vector<std::string>{"IntegerConstant(18446744073709551615)", "IntegerConstant(0xFFFFFFFFFFFFFFFF)",
                                   "Eof()"});
  }
  SECTION("Directives") {
    CHECK(reprs(".a .bCd .b0 .b9 .a_word ", p10) == std::vector<std::string>{"Directive(a)", "Directive(bCd)",
                                                                             "Directive(b0)", "Directive(b9)",
                                                                             "Directive(a_word)", "Eof()"});
    CHECK(reprs(".", p10) == std::vector<std::string>{"Invalid(.)", "Eof()"});
    CHECK(reprs(".0", p10) == std::vector<std::string>{"Invalid(.)", "IntegerConstant(0)", "Eof()"});
  }
  SECTION("Characters") {
    CHECK(reprs("'H'", p10) == std::vector<std::string>{"CharacterConstant(H)", "Eof()"});
    CHECK(reprs("'\"'", p10) == std::vector<std::string>{"CharacterConstant(\")", "Eof()"});
    CHECK(reprs("''", p10).front() == "Invalid(')");
    CHECK(reprs("'aa'", p10).front() == "Invalid(')");
    for (const std::string escape : {"\\n", "\\r", "\\t", "\\b", "\\\\", "\\0", "\\x7f"})
      CHECK(reprs("'" + escape + "'", p10) == std::vector<std::string>{"CharacterConstant(" + escape + ")", "Eof()"});
  }
  SECTION("Strings") {
    CHECK(reprs("\"Hello World\"", p10) == std::vector<std::string>{"StringLiteral(Hello World)", "Eof()"});
    CHECK(reprs("\"\\\"\"", p10) == std::vector<std::string>{"StringLiteral(\\\")", "Eof()"});
    CHECK(reprs(".SECTION \".text\", \"rw\"", p10) == std::vector<std::string>{"Directive(SECTION)",
                                                                               "StringLiteral(.text)", "Punctuator(,)",
                                                                               "StringLiteral(rw)", "Eof()"});
    CHECK(reprs("\"\\q\"", p10).front() == "Invalid(\")");
    for (const std::string escape : {"\\n", "\\r", "\\t", "\\b", "\\\\", "\\0", "\\x7f"})
      CHECK(reprs("\"hi" + escape + "\"", p10) == std::vector<std::string>{"StringLiteral(hi" + escape + ")", "Eof()"});
  }
  SECTION("Locations and resuming after an expression") {
    using pepp::tc::lex::TokenCategory;
    using pepp::tc::support::Location;
    Lexer lexer(pepp::tc::support::SeekableData("a: LDWA 1+2,i\n"), p10);
    CHECK(lexer.next_token()->location.span.lower() == Location(0, 0));
    CHECK(lexer.next_token()->location.span.lower() == Location(0, 3));
    const auto start = lexer.first_character();
    CHECK(start.location() == Location(0, 8));
    auto result = pepp::tc::expr::parse(lexer.cursor());
    auto *parsed = std::get_if<pepp::tc::expr::Parsed>(&result);
    REQUIRE(parsed);
    const auto expression = lexer.resume_after(parsed->after, start);
    CHECK(expression->is_category(TokenCategory::ExpressionPlaceholder));
    CHECK(expression->text == "1+2");
    CHECK(lexer.next_token()->is_punct(pepp::tc::lex::Punct::Comma));
    CHECK(lexer.next_token()->text == "i");
    CHECK(lexer.next_token()->category == TokenCategory::Newline);
  }
}
