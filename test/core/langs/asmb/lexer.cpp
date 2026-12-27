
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
#include "core/langs/asmb/asmb_lexer.hpp"
#include <catch.hpp>
#include <memory>
#include <string>
#include <vector>
#include "core/langs/asmb_pep/lexer.hpp"
#include "core/langs/asmb_riscv/lexer.hpp"
#include "core/langs/expr/parser.hpp"

namespace {
using pepp::tc::lex::AsmbLexer;
using pepp::tc::lex::AsmbOptions;

// The token_repr() of each token up to and including EoF.
std::vector<std::string> reprs(std::string text, AsmbOptions options) {
  AsmbLexer lexer(pepp::tc::support::SeekableData(text), std::move(options));
  std::vector<std::string> ret;
  do {
    ret.push_back(pepp::tc::lex::token_repr(*lexer.next_token()));
    REQUIRE(ret.size() < 100); // Fail instead of looping forever if the lexer stops advancing.
  } while (ret.back() != "EoF()");
  return ret;
}
} // namespace

TEST_CASE("Assembly lexer", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  const auto p10 = pepp::tc::lex::PepLexer::options();
  const auto rv = pepp::langs::RISCVLexer::options();
  SECTION("Whitespace, newlines, and punctuation") {
    CHECK(reprs("   \n  ", p10) == std::vector<std::string>{"Empty()", "EoF()"});
    CHECK(reprs("   ,\n,  ", p10) == std::vector<std::string>{"Literal(,)", "Empty()", "Literal(,)", "EoF()"});
    // Operators belong to the expression lexer.
    CHECK(reprs("   *\n&  ", p10) == std::vector<std::string>{"Invalid(*)", "Empty()", "Invalid(&)", "EoF()"});
    CHECK(reprs("+1 -", p10) == std::vector<std::string>{"Invalid(+)", "Integer(1)", "Invalid(-)", "EoF()"});
    CHECK(reprs("(,)", p10) == std::vector<std::string>{"Invalid(()", "Literal(,)", "Invalid())", "EoF()"});
    CHECK(reprs("(,)", rv) == std::vector<std::string>{"Literal(()", "Literal(,)", "Literal())", "EoF()"});
  }
  SECTION("Macro placeholders") {
    CHECK(reprs("\\@\\+\\()", p10) ==
          std::vector<std::string>{"MacroPlaceholder(@)", "MacroPlaceholder(+)", "MacroPlaceholder(())", "EoF()"});
    CHECK(reprs("\\foo\\bar", p10) ==
          std::vector<std::string>{"MacroPlaceholder(foo)", "MacroPlaceholder(bar)", "EoF()"});
  }
  SECTION("Comment") {
    CHECK(reprs(" ;Comment here\n", p10) ==
          std::vector<std::string>{"InlineComment(Comment here)", "Empty()", "EoF()"});
    CHECK(reprs(" #Comment here\n", rv) == std::vector<std::string>{"InlineComment(Comment here)", "Empty()", "EoF()"});
  }
  SECTION("Identifiers") {
    CHECK(reprs("a bCd b0 b9 a_word ", p10) == std::vector<std::string>{"Identifier(a)", "Identifier(bCd)",
                                                                        "Identifier(b0)", "Identifier(b9)",
                                                                        "Identifier(a_word)", "EoF()"});
    CHECK(reprs("a b.C.d b.0 b.9 a_w.ord ", rv) == std::vector<std::string>{"Identifier(a)", "Identifier(b.C.d)",
                                                                            "Identifier(b.0)", "Identifier(b.9)",
                                                                            "Identifier(a_w.ord)", "EoF()"});
    // Macro invocations.
    CHECK(reprs("@a @bCd @b0 @b9 @a_word", p10) == std::vector<std::string>{"Identifier(@a)", "Identifier(@bCd)",
                                                                            "Identifier(@b0)", "Identifier(@b9)",
                                                                            "Identifier(@a_word)", "EoF()"});
  }
  SECTION("Symbols") {
    CHECK(reprs("a: bCd: b0: b9: a_word:", p10) ==
          std::vector<std::string>{"Symbol(a)", "Symbol(bCd)", "Symbol(b0)", "Symbol(b9)", "Symbol(a_word)", "EoF()"});
    // Only ".L" followed by a colon is a local symbol. .local still parses as a dot command.
    CHECK(reprs(".Lloop: .L1: .local", rv) ==
          std::vector<std::string>{"Symbol(.Lloop)", "Symbol(.L1)", "DotCommand(local)", "EoF()"});
    CHECK(reprs(".Lloop", p10) == std::vector<std::string>{"DotCommand(Lloop)", "EoF()"});
  }
  SECTION("Integers") {
    CHECK(reprs("0 00 000 10 65537", p10) ==
          std::vector<std::string>{"Integer(0)", "Integer(0)", "Integer(0)", "Integer(10)", "Integer(65537)", "EoF()"});
    CHECK(reprs("0x0 0x00 0x000 0x10 0x10000", p10) == std::vector<std::string>{"Integer(0x0)", "Integer(0x0)",
                                                                                "Integer(0x0)", "Integer(0x10)",
                                                                                "Integer(0x10000)", "EoF()"});
    CHECK(reprs("0x", p10) == std::vector<std::string>{"Invalid(0x)", "EoF()"});
    // Literals past 64 bits saturate rather than becoming 0.
    CHECK(reprs("18446744073709551616 0x10000000000000000", p10) ==
          std::vector<std::string>{"Integer(18446744073709551615)", "Integer(0xFFFFFFFFFFFFFFFF)", "EoF()"});
  }
  SECTION("Dot commands") {
    CHECK(reprs(".a .bCd .b0 .b9 .a_word ", p10) == std::vector<std::string>{"DotCommand(a)", "DotCommand(bCd)",
                                                                             "DotCommand(b0)", "DotCommand(b9)",
                                                                             "DotCommand(a_word)", "EoF()"});
    CHECK(reprs(".", p10) == std::vector<std::string>{"Invalid(.)", "EoF()"});
    CHECK(reprs(".0", p10) == std::vector<std::string>{"Invalid(.)", "Integer(0)", "EoF()"});
  }
  SECTION("Characters") {
    CHECK(reprs("'H'", p10) == std::vector<std::string>{"CharacterConstant(H)", "EoF()"});
    CHECK(reprs("'\"'", p10) == std::vector<std::string>{"CharacterConstant(\")", "EoF()"});
    CHECK(reprs("''", p10).front() == "Invalid(')");
    CHECK(reprs("'aa'", p10).front() == "Invalid(')");
    for (const std::string escape : {"\\n", "\\r", "\\t", "\\b", "\\\\", "\\0", "\\x7f"})
      CHECK(reprs("'" + escape + "'", p10) == std::vector<std::string>{"CharacterConstant(" + escape + ")", "EoF()"});
  }
  SECTION("Strings") {
    CHECK(reprs("\"Hello World\"", p10) == std::vector<std::string>{"StringConstant(Hello World)", "EoF()"});
    CHECK(reprs("\"\\\"\"", p10) == std::vector<std::string>{"StringConstant(\\\")", "EoF()"});
    CHECK(reprs(".SECTION \".text\", \"rw\"", p10) == std::vector<std::string>{"DotCommand(SECTION)",
                                                                               "StringConstant(.text)", "Literal(,)",
                                                                               "StringConstant(rw)", "EoF()"});
    CHECK(reprs("\"\\q\"", p10).front() == "Invalid(\")");
    for (const std::string escape : {"\\n", "\\r", "\\t", "\\b", "\\\\", "\\0", "\\x7f"})
      CHECK(reprs("\"hi" + escape + "\"", p10) ==
            std::vector<std::string>{"StringConstant(hi" + escape + ")", "EoF()"});
  }
  SECTION("Locations and resuming after an expression") {
    using pepp::tc::lex::TokenCategory;
    using pepp::tc::support::Location;
    AsmbLexer lexer(pepp::tc::support::SeekableData("a: LDWA 1+2,i\n"), p10);
    CHECK(lexer.next_token()->location.span.lower() == Location(0, 0));
    CHECK(lexer.next_token()->location.span.lower() == Location(0, 3));
    const auto start = lexer.first_character();
    CHECK(start.location() == Location(0, 8));
    auto result = pepp::tc::expr::parse(lexer.cursor());
    auto *parsed = std::get_if<pepp::tc::expr::Parsed>(&result);
    REQUIRE(parsed);
    const auto expression = lexer.resume_after(parsed->after, start);
    CHECK(expression->is_category(pepp::tc::lex::AsmbCategory::ExpressionPlaceholder));
    CHECK(expression->text == "1+2");
    CHECK(lexer.next_token()->is_punct(pepp::tc::lex::AsmbPunct::Comma));
    CHECK(lexer.next_token()->text == "i");
    CHECK(lexer.next_token()->category == TokenCategory::Newline);
  }
}
