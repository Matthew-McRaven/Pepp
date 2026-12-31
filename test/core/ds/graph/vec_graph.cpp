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

#include "core/ds/graph/vec_graph.hpp"
#include <algorithm>
#include <array>
#include <catch.hpp>
#include <limits>
#include <stdexcept>
#include <utility>

TEST_CASE("VecGraph", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  // successors() must keep edge order, so separate node 2's edges and give them descending targets.
  const std::array<std::pair<u32, int>, 3> edges{{{2, 5}, {0, 7}, {2, 1}}};
  const pepp::bts::VecGraph<int> graph(3, edges);
  CHECK(std::ranges::equal(graph.successors(2), std::array{5, 1}));
  CHECK(graph.size() == 3);
  CHECK(graph.successors(1).empty());
  CHECK_THROWS_AS(graph.successors(3), std::out_of_range);
  CHECK_THROWS_AS(graph.successors(std::numeric_limits<u32>::max()), std::out_of_range);
  CHECK_THROWS_AS((pepp::bts::VecGraph<int>{2, edges}), std::out_of_range);
}
