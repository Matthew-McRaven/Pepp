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

#include "core/compile/ir_ssa/analysis/dominance_frontier.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include "./diamond_loop.hpp"

TEST_CASE("IL dominance frontiers", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  DiamondLoop shape;
  auto &[module, sources, fn, start, left, right, join, header, body, done, dead] = shape;

  const ControlFlowGraph cfg(fn);
  const DominanceFrontier frontiers(fn, cfg, DominatorTree(fn, cfg));
  CHECK(std::ranges::equal(frontiers.find(left), std::array{join}));
  CHECK(std::ranges::equal(frontiers.find(right), std::array{join}));
  // The header is in its own frontier because of the back edge.
  CHECK(std::ranges::equal(frontiers.find(header), std::array{header}));
  CHECK(std::ranges::equal(frontiers.find(body), std::array{header}));
  for (const Block *block : {start, join, done, dead}) CHECK(frontiers.find(block).empty());
}
