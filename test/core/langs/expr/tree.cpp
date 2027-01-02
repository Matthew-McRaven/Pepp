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
#include "core/langs/expr/tree.hpp"
#include <catch.hpp>
#include <vector>
#include "expr_parser.hpp"

TEST_CASE("Expression tree", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace bits;
  using namespace pepp::tc::expr;
  using expr_test::tree_of;
  using Integer = pepp::tc::expr::Integer;
  using K = Kind;

  SECTION("Each node type's KIND, narrowed to the operator") {
    STATIC_REQUIRE(Integer::KIND == K::Integer);
    STATIC_REQUIRE(Binary::KIND == K::AnyBinary);
    STATIC_REQUIRE(any(Binary::KIND & kind(BinaryOp::Subtract)));
    STATIC_REQUIRE(none(Unary::KIND & kind(BinaryOp::Subtract)));
    // Postorder: operands before their operator, which is how the nodes are stored.
    CHECK(tree_of("sym + 1").kinds() == std::vector<K>{K::Identifier, K::Integer, K::Add});
    CHECK(tree_of("-(a - 'b') * 2").kinds() ==
          std::vector<K>{K::Identifier, K::Character, K::Subtract, K::Parens, K::Minus, K::Integer, K::Multiply});
  }
  SECTION("Tests for integral constant expressions") {
    CHECK(is_constant_expression(tree_of("-(1 + 'a') * 0x2")));
    CHECK(!is_constant_expression(tree_of("1 + (2 * sym)")));
    CHECK(is_constant_expression(Tree{}));
    Tree here;
    here.add(LocationCounter{"<.0>"});
    CHECK(!is_constant_expression(here));
  }
  SECTION("to_infix() inserts the parentheses required by precedence") {
    Tree tree;
    const auto sum = tree.add(Binary{BinaryOp::Add, tree.add(Identifier{"a"}), tree.add(Identifier{"b"})});
    tree.add(Binary{BinaryOp::Multiply, sum, tree.add(Identifier{"c"})});
    CHECK(to_infix(tree) == "(a + b) * c");
  }
  SECTION("Pattern matching") {
    // symbol + constant, which is a common pattern for relocations.
    const std::vector<K> sym_plus_const = {K::Identifier, K::Constant, K::Add};
    CHECK(matches(tree_of("sym + 1").kinds(), sym_plus_const));
    CHECK(matches(tree_of("sym + 'c'").kinds(), sym_plus_const));
    CHECK(!matches(tree_of("1 + sym").kinds(), sym_plus_const));     // Operands in the wrong order.
    CHECK(!matches(tree_of("sym - 1").kinds(), sym_plus_const));     // Wrong operator.
    CHECK(!matches(tree_of("sym + 1 + 2").kinds(), sym_plus_const)); // Wrong tree structure.
    CHECK(!matches(tree_of("sym").kinds(), sym_plus_const));

    const std::vector<K> add_or_sub = {K::Identifier, K::Constant, K::Add | K::Subtract};
    CHECK(matches(tree_of("sym - 1").kinds(), add_or_sub));
    CHECK(matches(tree_of("1 * 2").kinds(), std::vector<K>{K::Constant, K::Constant, K::AnyBinary}));
  }
}
