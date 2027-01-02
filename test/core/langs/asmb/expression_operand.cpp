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

#include "core/langs/asmb/parse/expression_operand.hpp"
#include <catch.hpp>
#include "core/langs/asmb/parse/lexer.hpp"

TEST_CASE("An expression operand's token covers its parentheses", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  asmb::Lexer lexer(support::SeekableData("LDWA  (1+2)*3,i\n"));
  asmb::Tokens tokens(lexer);
  tokens.advance();
  REQUIRE(*asmb::parse_expression(tokens, lexer, {}));
  CHECK(tokens.matched().back()->text == "(1+2)*3");
  CHECK(tokens.matched().back()->location.span.lower().column == 6);
}
