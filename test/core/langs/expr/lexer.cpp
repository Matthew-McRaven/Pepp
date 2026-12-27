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
          std::vector<std::string>{"Identifier(a)", "Invalid(.)", "Identifier(b)", "Invalid(.)", "EoF()"});
    // Only leading, so a lone . is the location counter and .Lx a GNU local label.
    CHECK(reprs("a.b . .Lx %hi", {.identifiers = Identifiers::LeadingDot, .percent_identifiers = true}) ==
          std::vector<std::string>{"Identifier(a)", "Identifier(.b)", "Literal(.)", "Identifier(.Lx)",
                                   "Identifier(%hi)", "EoF()"});
    // main.0 is a static local in GCC's output.
    CHECK(reprs("main.0 .L1 . a.b+1 x$ $x é2", {.identifiers = Identifiers::Gas}) ==
          std::vector<std::string>{"Identifier(main.0)", "Identifier(.L1)", "Literal(.)", "Identifier(a.b)",
                                   "Literal(+)", "Integer(1)", "Identifier(x$)", "Identifier($x)", "Identifier(é2)",
                                   "EoF()"});
  }
  SECTION("% may start an identifier depending on lexer options") {
    CHECK(reprs("%hi a%b", {.percent_identifiers = true}) ==
          std::vector<std::string>{"Identifier(%hi)", "Identifier(a)", "Identifier(%b)", "EoF()"});
    // When free standing or percent is not in identifiers, % is a literal
    CHECK(reprs("%hi a % b") == std::vector<std::string>{"Literal(%)", "Identifier(hi)", "Identifier(a)", "Literal(%)",
                                                         "Identifier(b)", "EoF()"});
  }
  SECTION("Various integers") {
    CHECK(reprs("0 42 0x1F 0XfF") ==
          std::vector<std::string>{"Integer(0)", "Integer(42)", "Integer(0x1F)", "Integer(0xFF)", "EoF()"});
    CHECK(reprs("18446744073709551615 0xFFFFFFFFFFFFFFFF") ==
          std::vector<std::string>{"Integer(18446744073709551615)", "Integer(0xFFFFFFFFFFFFFFFF)", "EoF()"});
    // Signs are operators, not part of the integer.
    CHECK(reprs("-5 +5") == std::vector<std::string>{"Literal(-)", "Integer(5)", "Literal(+)", "Integer(5)", "EoF()"});
    // Like the assembler's lexer, a digit run ends at the first non-digit.
    CHECK(reprs("12ab") == std::vector<std::string>{"Integer(12)", "Identifier(ab)", "EoF()"});
  }
  SECTION("All operators") {
    CHECK(reprs("<< >> <= >= == != && || + - * / % < > & ^ | ~ ! ( ) ,") ==
          std::vector<std::string>{"Literal(<<)", "Literal(>>)", "Literal(<=)", "Literal(>=)", "Literal(==)",
                                   "Literal(!=)", "Literal(&&)", "Literal(||)", "Literal(+)",  "Literal(-)",
                                   "Literal(*)",  "Literal(/)",  "Literal(%)",  "Literal(<)",  "Literal(>)",
                                   "Literal(&)",  "Literal(^)",  "Literal(|)",  "Literal(~)",  "Literal(!)",
                                   "Literal(()",  "Literal())",  "Literal(,)",  "EoF()"});
    CHECK(reprs("a<<<b") ==
          std::vector<std::string>{"Identifier(a)", "Literal(<<)", "Literal(<)", "Identifier(b)", "EoF()"});
    CHECK(reprs("a&&&b") ==
          std::vector<std::string>{"Identifier(a)", "Literal(&&)", "Literal(&)", "Identifier(b)", "EoF()"});
  }
  SECTION("Identifiers and character constants") {
    CHECK(reprs("foo _bar x2") ==
          std::vector<std::string>{"Identifier(foo)", "Identifier(_bar)", "Identifier(x2)", "EoF()"});
    // The token holds the text between the quotes; escapes are decoded by bits::escaped_to_byte().
    CHECK(reprs(R"('a' '\n' '\x41' '\'')") ==
          std::vector<std::string>{"CharacterConstant(a)", R"(CharacterConstant(\n))", R"(CharacterConstant(\x41))",
                                   R"(CharacterConstant(\'))", "EoF()"});
    CHECK(reprs(R"('\"' '\f')") ==
          std::vector<std::string>{R"(CharacterConstant(\"))", R"(CharacterConstant(\f))", "EoF()"});
  }
  SECTION("An assortment of invalid tokens") {
    CHECK(reprs(R"(; " = $ #)") ==
          std::vector<std::string>{"Invalid(;)", "Invalid(\")", "Invalid(=)", "Invalid($)", "Invalid(#)", "EoF()"});
    CHECK(reprs("0x") == std::vector<std::string>{"Invalid(0x)", "EoF()"});
    CHECK(reprs("18446744073709551616") ==
          std::vector<std::string>{"Invalid(18446744073709551616)", "EoF()"}); // Exceeds 64 bits.
    CHECK(reprs("'ab'") == std::vector<std::string>{"Invalid(')", "Identifier(ab)", "Invalid(')", "EoF()"});
    // No name may contain a no-break space, a curly quote, or a truncated UTF-8 sequence, so each byte becomes Invalid.
    CHECK(reprs("\xC2\xA0 \xE2\x80\x99 \xC3", {.identifiers = pepp::tc::expr::Options::Identifiers::Gas}) ==
          std::vector<std::string>{"Invalid(\xC2)", "Invalid(\xA0)", "Invalid(\xE2)", "Invalid(\x80)", "Invalid(\x99)",
                                   "Invalid(\xC3)", "EoF()"});
  }
  SECTION("Whitespace and newlines") {
    CHECK(reprs("") == std::vector<std::string>{"EoF()"});
    CHECK(reprs(" \t a \r\n b ") == std::vector<std::string>{"Identifier(a)", "Newline()", "Identifier(b)", "EoF()"});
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
