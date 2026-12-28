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

#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include "./diamond_loop.hpp"

TEST_CASE("IL dominator tree", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  DiamondLoop shape;
  auto &[module, sources, fn, start, left, right, join, header, body, done, dead] = shape;

  const DominatorTree tree(fn, ControlFlowGraph(fn));
  CHECK(tree.idom(start) == nullptr);
  CHECK(tree.idom(join) == start);
  CHECK(tree.idom(header) == join);
  CHECK(tree.idom(dead) == nullptr);
  CHECK(std::ranges::equal(tree.children(start), std::array{left, right, join}));
  CHECK(std::ranges::equal(tree.children(header), std::array{body, done}));
  CHECK(tree.children(left).empty());
  CHECK(tree.level(start) == 0);
  CHECK(tree.level(done) == 3);

  CHECK(tree.properly_dominates(join, body));
  CHECK(!tree.properly_dominates(body, join));
  CHECK(tree.dominates(header, header));
  CHECK(!tree.properly_dominates(header, header));
  CHECK(!tree.dominates(left, join));
  CHECK(!tree.dominates(join, left));
  CHECK(!tree.dominates(start, dead));
  CHECK(!tree.dominates(dead, join));

  CHECK(tree.find_nearest_common_dominator(body, done) == header);
  CHECK(tree.find_nearest_common_dominator(left, body) == start);
  CHECK(tree.find_nearest_common_dominator(header, body) == header);
  CHECK(tree.find_nearest_common_dominator(nullptr, left) == left);
  CHECK(tree.find_nearest_common_dominator(dead, left) == nullptr);
}
