/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/expr/lexer.hpp"
#include <catch.hpp>
#include <string>
#include <vector>
#include "../../compile/lex/lex_all.hpp"

namespace {
namespace lex = pepp::tc::lex;
using pepp::tc::expr::Lexer;
using pepp::tc::support::Location;
using pepp::tc::support::SeekableData;

// The token_repr() of each token, so a whole token stream can be compared at once.
std::vector<std::string> reprs(std::string text, pepp::tc::expr::Options options = {}) {
  Lexer lexer(SeekableData(text), options);
  std::vector<std::string> ret;
  for (const auto &token : lex_all(lexer, 100)) ret.push_back(pepp::tc::expr::token_repr(token));
  return ret;
}
} // namespace

TEST_CASE("Expression lexer", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  SECTION("full-stop/. depends on the lexer's options") {
    using Identifiers = pepp::tc::expr::Options::Identifiers;
    // Disabled
    CHECK(reprs("a.b .") ==
          std::vector<std::string>{"Identifier(a)", "Invalid(.)", "Identifier(b)", "Invalid(.)", "Eof()"});
    // Only leading, so a lone . is the location counter and .Lx a GNU local label.
    CHECK(reprs("a.b . .Lx %hi", {.identifiers = Identifiers::LeadingDot, .percent_identifiers = true}) ==
          std::vector<std::string>{"Identifier(a)", "Identifier(.b)", "Punctuator(.)", "Identifier(.Lx)",
                                   "Identifier(%hi)", "Eof()"});
    // main.0 is a static local in GCC's output.
    CHECK(reprs("main.0 .L1 . a.b+1 x$ $x é2", {.identifiers = Identifiers::Gas}) ==
          std::vector<std::string>{"Identifier(main.0)", "Identifier(.L1)", "Punctuator(.)", "Identifier(a.b)",
                                   "Punctuator(+)", "IntegerConstant(1)", "Identifier(x$)", "Identifier($x)",
                                   "Identifier(é2)", "Eof()"});
  }
  SECTION("% may start an identifier depending on lexer options") {
    CHECK(reprs("%hi a%b", {.percent_identifiers = true}) ==
          std::vector<std::string>{"Identifier(%hi)", "Identifier(a)", "Identifier(%b)", "Eof()"});
    // Without percent_identifiers, % is a punctuator.
    CHECK(reprs("%hi a % b") == std::vector<std::string>{"Punctuator(%)", "Identifier(hi)", "Identifier(a)",
                                                         "Punctuator(%)", "Identifier(b)", "Eof()"});
  }
  SECTION("Various integers") {
    CHECK(reprs("0 42 0x1F 0XfF") == std::vector<std::string>{"IntegerConstant(0)", "IntegerConstant(42)",
                                                              "IntegerConstant(0x1F)", "IntegerConstant(0xFF)",
                                                              "Eof()"});
    CHECK(reprs("18446744073709551615 0xFFFFFFFFFFFFFFFF") ==
          std::vector<std::string>{"IntegerConstant(18446744073709551615)", "IntegerConstant(0xFFFFFFFFFFFFFFFF)",
                                   "Eof()"});
    // Signs are operators, not part of the integer.
    CHECK(reprs("-5 +5") == std::vector<std::string>{"Punctuator(-)", "IntegerConstant(5)", "Punctuator(+)",
                                                     "IntegerConstant(5)", "Eof()"});
    // Like the assembler's lexer, a digit run ends at the first non-digit.
    CHECK(reprs("12ab") == std::vector<std::string>{"IntegerConstant(12)", "Identifier(ab)", "Eof()"});
  }
  SECTION("All operators") {
    CHECK(reprs("<< >> <= >= == != && || + - * / % < > & ^ | ~ ! ( ) ,") ==
          std::vector<std::string>{"Punctuator(<<)", "Punctuator(>>)", "Punctuator(<=)", "Punctuator(>=)",
                                   "Punctuator(==)", "Punctuator(!=)", "Punctuator(&&)", "Punctuator(||)",
                                   "Punctuator(+)",  "Punctuator(-)",  "Punctuator(*)",  "Punctuator(/)",
                                   "Punctuator(%)",  "Punctuator(<)",  "Punctuator(>)",  "Punctuator(&)",
                                   "Punctuator(^)",  "Punctuator(|)",  "Punctuator(~)",  "Punctuator(!)",
                                   "Punctuator(()",  "Punctuator())",  "Punctuator(,)",  "Eof()"});
    CHECK(reprs("a<<<b") ==
          std::vector<std::string>{"Identifier(a)", "Punctuator(<<)", "Punctuator(<)", "Identifier(b)", "Eof()"});
    CHECK(reprs("a&&&b") ==
          std::vector<std::string>{"Identifier(a)", "Punctuator(&&)", "Punctuator(&)", "Identifier(b)", "Eof()"});
  }
  SECTION("Identifiers and character constants") {
    CHECK(reprs("foo _bar x2") ==
          std::vector<std::string>{"Identifier(foo)", "Identifier(_bar)", "Identifier(x2)", "Eof()"});
    // The token holds the text between the quotes; escapes are decoded by bits::escaped_to_byte().
    CHECK(reprs(R"('a' '\n' '\x41' '\'')") ==
          std::vector<std::string>{"CharacterConstant(a)", R"(CharacterConstant(\n))", R"(CharacterConstant(\x41))",
                                   R"(CharacterConstant(\'))", "Eof()"});
    CHECK(reprs(R"('\"' '\f')") ==
          std::vector<std::string>{R"(CharacterConstant(\"))", R"(CharacterConstant(\f))", "Eof()"});
  }
  SECTION("An assortment of invalid tokens") {
    CHECK(reprs(R"(; " = $ #)") ==
          std::vector<std::string>{"Invalid(;)", "Invalid(\")", "Invalid(=)", "Invalid($)", "Invalid(#)", "Eof()"});
    CHECK(reprs("0x") == std::vector<std::string>{"Invalid(0x)", "Eof()"});
    CHECK(reprs("18446744073709551616") ==
          std::vector<std::string>{"Invalid(18446744073709551616)", "Eof()"}); // Exceeds 64 bits.
    CHECK(reprs("'ab'") == std::vector<std::string>{"Invalid(')", "Identifier(ab)", "Invalid(')", "Eof()"});
    // No name may contain a no-break space, a curly quote, or a truncated UTF-8 sequence, so each byte becomes Invalid.
    CHECK(reprs("\xC2\xA0 \xE2\x80\x99 \xC3", {.identifiers = pepp::tc::expr::Options::Identifiers::Gas}) ==
          std::vector<std::string>{"Invalid(\xC2)", "Invalid(\xA0)", "Invalid(\xE2)", "Invalid(\x80)", "Invalid(\x99)",
                                   "Invalid(\xC3)", "Eof()"});
  }
  SECTION("Whitespace and newlines") {
    CHECK(reprs("") == std::vector<std::string>{"Eof()"});
    CHECK(reprs(" \t a \r\n b ") == std::vector<std::string>{"Identifier(a)", "Newline()", "Identifier(b)", "Eof()"});
  }
  SECTION("Locations are relative to the start of the input") {
    Lexer lexer(SeekableData("  ab+0x10", Location(2, 5)));
    const auto start = lexer.first_character();
    const auto tokens = lex_all(lexer, 100);
    REQUIRE(tokens.size() == 4);
    CHECK(tokens[0].location.span.lower() == Location(2, 7)); // ab
    CHECK(tokens[0].location.span.upper() == Location(2, 9));
    CHECK(tokens[1].location.span.lower() == Location(2, 9));  // +
    CHECK(tokens[2].location.span.lower() == Location(2, 10)); // 0x10
    CHECK(tokens[2].location.span.upper() == Location(2, 14));
    // Rewind as if a sub-parser had read ab.
    auto after = start;
    after.skip(2);
    const auto *placeholder = lexer.resume_after(after, start);
    CHECK(placeholder->category == lex::TokenCategory::ExpressionPlaceholder);
    CHECK(placeholder->text == "ab");
    CHECK(placeholder->location.span.lower() == Location(2, 7));
    CHECK(lexer.next_token()->text == "+");
  }
}
