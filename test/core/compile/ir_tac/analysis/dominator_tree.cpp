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

#include "core/compile/ir_tac/analysis/dominator_tree.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <string_view>
#include <utility>
#include <vector>
#include "./diamond_loop.hpp"

TEST_CASE("IL dominator tree", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;

  DiamondLoop shape;
  auto &[module, sources, fn, start, left, right, join, header, body, done] = shape;

  const DominatorTree tree(fn, ControlFlowGraph(fn));
  CHECK(tree.idom(start) == nullptr);
  CHECK(tree.idom(join) == start);
  CHECK(tree.idom(header) == join);
  CHECK(std::ranges::equal(tree.children(start), std::array{left, right, join}));
  CHECK(std::ranges::equal(tree.children(header), std::array{body, done}));
  CHECK(tree.children(left).empty());

  CHECK(tree.properly_dominates(join, body));
  CHECK(!tree.properly_dominates(body, join));
  CHECK(tree.dominates(header, header));
  CHECK(!tree.properly_dominates(header, header));
  CHECK(!tree.dominates(left, join));
  CHECK(!tree.dominates(join, left));

  CHECK(tree.find_nearest_common_dominator(body, done) == header);
  CHECK(tree.find_nearest_common_dominator(left, body) == start);
  CHECK(tree.find_nearest_common_dominator(header, body) == header);
  CHECK(tree.find_nearest_common_dominator(nullptr, left) == left);
}

TEST_CASE("IL dominator tree of an irreducible graph", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;

  // The loop of ^c and ^d has two entries. Both ^e and ^f have a semidominator above their parent.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  Function &fn = parse_function(R"(define @f() {
^a:
  brif 0, ^b, ^d
^b:
  brif 0, ^c, ^g
^c:
  brif 0, ^d, ^e
^d:
  brif 0, ^c, ^f
^e:
  jump ^f
^f:
  brif 0, ^e, ^h
^g:
  jump ^h
^h:
  ret
}
)",
                                module, sources);
  const DominatorTree tree(fn, ControlFlowGraph(fn));
  const auto block = [&](std::string_view name) { return find_block(fn, module, name); };
  for (const auto &[name, idom] : std::array<std::pair<const char *, const char *>, 7>{
           {{"b", "a"}, {"c", "a"}, {"d", "a"}, {"e", "a"}, {"f", "a"}, {"g", "b"}, {"h", "a"}}}) {
    CAPTURE(name);
    CHECK(tree.idom(block(name)) == block(idom));
  }
  for (const Block *below : fn.blocks) {
    std::vector<const Block *> dominators;
    for (const Block *at = below; at; at = tree.idom(at)) dominators.push_back(at);
    for (const Block *above : fn.blocks)
      CHECK(tree.dominates(above, below) == std::ranges::contains(dominators, above));
  }
}
