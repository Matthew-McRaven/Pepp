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

#include "core/langs/asmb/expression_operand.hpp"
#include <catch.hpp>
#include "core/langs/asmb/asmb_lexer.hpp"

TEST_CASE("An expression operand replays after a rollback", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  lex::AsmbLexer lexer(support::SeekableData("1+2,i\n"));
  lex::AsmbCursor cursor(lexer);
  std::vector<parser::ExpressionResult> expressions;
  lex::AsmbCursor::Savepoint start(cursor);

  const auto first = parser::parse_expression(cursor, lexer, expressions, {});
  REQUIRE(first.has_value());
  REQUIRE(*first);
  CHECK(cursor.matched().size() == 1);

  start.rollback();
  const auto second = parser::parse_expression(cursor, lexer, expressions, {});
  REQUIRE(second.has_value());
  CHECK(*second == *first);
  CHECK(cursor.matched().size() == 1);
  CHECK(cursor.advance().category == lex::TokenCategory::Punctuator);
}

TEST_CASE("An expression operand's token covers its parentheses", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  lex::AsmbLexer lexer(support::SeekableData("LDWA  (1+2)*3,i\n"));
  lex::AsmbCursor cursor(lexer);
  std::vector<parser::ExpressionResult> expressions;
  cursor.advance();
  REQUIRE(*parser::parse_expression(cursor, lexer, expressions, {}));
  CHECK(cursor.matched().back()->text == "(1+2)*3");
  CHECK(cursor.matched().back()->location.span.lower().column == 6);
}
