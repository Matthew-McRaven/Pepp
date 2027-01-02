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
#include "core/langs/expr/operators.hpp"
#include <catch.hpp>
#include "core/compile/lex/punct.hpp"

TEST_CASE("Expression operators", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::expr;
  namespace lex = pepp::tc::lex;
  const auto punct_token = [](lex::Punct punct) {
    lex::TokenHeader token;
    token.category = lex::TokenCategory::Punctuator;
    token.set_subcategory(punct);
    return token;
  };

  SECTION("Operator lookup and predicates") {
    CHECK_FALSE(binary_op_of(punct_token(lex::Punct::Bang)));
    CHECK_FALSE(compound_op_of(punct_token(lex::Punct::Eq)));
    using enum BinaryOp;
    CHECK(is_equality_op(NotEqual));
    CHECK_FALSE(is_equality_op(Less));
    CHECK(is_comparison_op(Less));
    CHECK_FALSE(is_comparison_op(Add));
    CHECK(short_circuits(LogicalAnd, false));
    CHECK(short_circuits(LogicalOr, true));
    CHECK_FALSE(short_circuits(LogicalOr, false));
  }
}
