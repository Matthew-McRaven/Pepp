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
#include "core/langs/ldscript/lexer.hpp"
#include <catch.hpp>
#include <string>
#include <variant>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/expr/parser.hpp"
#include "lex_all.hpp"

namespace {
using pepp::tc::ldscript::Lexer;
using pepp::tc::ldscript::token_repr;
using pepp::tc::support::SeekableData;

// Return the token_repr() of each token up to Eof.
std::vector<std::string> reprs(std::string text) {
  Lexer lexer{SeekableData(text)};
  std::vector<std::string> ret;
  for (const auto &token : lex_all(lexer, 100)) ret.push_back(token_repr(token));
  return ret;
}
} // namespace

TEST_CASE("ld script lexer", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  CHECK(reprs("x=1 *(.text.*) -lc # c\n/* d\n */ \"a b\" {}") ==
        std::vector<std::string>{"Identifier(x)", "Punctuator(=)", "Identifier(1)", "Identifier(*)", "Punctuator(()",
                                 "Identifier(.text.*)", "Punctuator())", "Identifier(-lc)", "InlineComment( c)",
                                 "BlockComment( d\n )", "StringLiteral(a b)", "Punctuator({)", "Punctuator(})",
                                 "Eof()"});
  CHECK(reprs("<<= >>= += -= *= /= &= |= : , ;") ==
        std::vector<std::string>{"Punctuator(<<=)", "Punctuator(>>=)", "Punctuator(+=)", "Punctuator(-=)",
                                 "Punctuator(*=)", "Punctuator(/=)", "Punctuator(&=)", "Punctuator(|=)",
                                 "Punctuator(:)", "Punctuator(,)", "Punctuator(;)", "Eof()"});
  // An unclosed string or comment consumes the rest of the input.
  CHECK(reprs("a \"b c") == std::vector<std::string>{"Identifier(a)", "Invalid(\"b c)", "Eof()"});
  CHECK(reprs("a /* b") == std::vector<std::string>{"Identifier(a)", "Invalid(/* b)", "Eof()"});
  CHECK(pepp::tc::ldscript::is_unquoted_identifier(".text.*"));
  CHECK(!pepp::tc::ldscript::is_unquoted_identifier("a b"));
}

TEST_CASE("ld script lexer preserves the source span of an expression",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  ldscript::Lexer lexer{support::SeekableData("\n 1+2;")};
  lex::TokenBuffer<ldscript::Token, ldscript::Lexer> buffer(lexer);

  const auto first = lexer.first_character();
  auto result = expr::parse(lexer.cursor(), {.newline_whitespace = true});
  auto *parsed = std::get_if<expr::Parsed>(&result);
  REQUIRE(parsed);
  buffer.push(lexer.resume_after(parsed->after, first));
  const auto &placeholder = buffer.advance();
  CHECK(token_repr(placeholder) == "ExpressionPlaceholder(1+2)");
  CHECK(placeholder.location.span.lower() == first.location());
  CHECK(buffer.end_location() == parsed->after.location());
  CHECK(token_repr(buffer.advance()) == "Punctuator(;)");
}
