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
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/expr/parser.hpp"

namespace {
using pepp::tc::ldscript::Lexer;
using pepp::tc::ldscript::token_repr;
using pepp::tc::support::SeekableData;

// Return the token_repr() of each token up to EoF.
std::vector<std::string> reprs(std::string text) {
  Lexer lexer{SeekableData(text)};
  std::vector<std::string> ret;
  do {
    ret.push_back(token_repr(*lexer.next_token()));
    REQUIRE(ret.size() < 100); // Fail instead of looping forever if the lexer stops advancing.
  } while (ret.back() != "EoF()");
  return ret;
}
} // namespace

TEST_CASE("ld script lexer", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using V = std::vector<std::string>;
  CHECK(reprs("x=1 *(.text.*) -lc # c\n/* d\n */ \"a b\" {}") ==
        V{"Identifier(x)", "Literal(=)", "Identifier(1)", "Identifier(*)", "Literal(()", "Identifier(.text.*)",
          "Literal())", "Identifier(-lc)", "InlineComment( c)", "BlockComment( d\n )", "StringConstant(a b)",
          "Literal({)", "Literal(})", "EoF()"});
  // An unclosed string or comment consumes the rest of the input.
  CHECK(reprs("a \"b c") == V{"Identifier(a)", "Invalid(\"b c)", "EoF()"});
  CHECK(reprs("a /* b") == V{"Identifier(a)", "Invalid(/* b)", "EoF()"});
  CHECK(pepp::tc::ldscript::is_unquoted_identifier(".text.*"));
  CHECK(!pepp::tc::ldscript::is_unquoted_identifier("a b"));
}

TEST_CASE("ld script lexer keeps the expression of a placeholder",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  ldscript::Lexer lexer{support::SeekableData("1+2;")};
  lex::TokenBuffer<ldscript::Lexer, ldscript::Token> buffer(lexer);
  lex::TokenBuffer<ldscript::Lexer, ldscript::Token>::Savepoint start(buffer);

  auto result = expr::parse(lexer.cursor());
  auto *parsed = std::get_if<expr::Parsed>(&result);
  REQUIRE(parsed);
  const auto first = parsed->locations[parsed->tree.root()].lower();
  buffer.push(lexer.resume_after(parsed->after, first, std::move(parsed->tree)));
  const auto &placeholder = buffer.advance();
  CHECK(token_repr(placeholder) == "ExpressionPlaceholder(1+2)");
  CHECK(!lexer.expression(placeholder).empty());
  CHECK(buffer.end_location() == placeholder.location.span.upper());

  start.rollback();
  CHECK(&buffer.advance() == &placeholder);
  CHECK(token_repr(buffer.advance()) == "Literal(;)");
}
