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

#include "core/ds/graph/undirected_graph.hpp"
#include <algorithm>
#include <array>
#include <catch.hpp>
#include <stdexcept>
#include <vector>
#include "core/ds/graph/chaitin_coloring.hpp"
#include "core/ds/insert_sorted.hpp"
#include "core/ds/sort_unique.hpp"

TEST_CASE("UndirectedGraph", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  pepp::bts::UndirectedGraph graph(4);
  CHECK(graph.size() == 4);
  // Neighbors come back in increasing order, so add node 1's edges out of order, one with node 1 second.
  graph.add_edge(1, 3);
  graph.add_edge(0, 1);
  graph.add_edge(1, 2);
  // A repeated edge and an edge from a node to itself must change nothing.
  graph.add_edge(3, 1);
  graph.add_edge(2, 2);
  CHECK(std::ranges::equal(graph.neighbors(1), std::array{0u, 2u, 3u}));
  CHECK(std::ranges::equal(graph.neighbors(2), std::array{1u}));
  CHECK(std::ranges::equal(graph.neighbors(3), std::array{1u}));
  CHECK(graph.has_edge(1, 3));
  CHECK(graph.has_edge(3, 1));
  CHECK_FALSE(graph.has_edge(0, 2));
  CHECK_THROWS_AS(graph.add_edge(0, 4), std::out_of_range);
  CHECK(std::ranges::equal(graph.neighbors(0), std::array{1u}));

  std::vector<u32> values{5, 2, 9, 5, 2};
  pepp::bts::sort_unique(values);
  CHECK(values == std::vector<u32>{2, 5, 9});
  pepp::bts::insert_sorted(values, 1u);
  pepp::bts::insert_sorted(values, 7u);
  pepp::bts::insert_sorted(values, 11u);
  CHECK(values == std::vector<u32>{1, 2, 5, 7, 9, 11});
}

TEST_CASE("chaitin_coloring", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  // A path 0-2-3-1. Coloring the nodes in numeric order would give 3 a third color.
  pepp::bts::UndirectedGraph path(4);
  path.add_edge(0, 2);
  path.add_edge(2, 3);
  path.add_edge(3, 1);
  CHECK(pepp::bts::chaitin_coloring(path, std::vector<std::vector<u32>>(4)) == std::vector<u32>{0, 1, 1, 0});

  // Node 0 can't take the color of its neighbor despite the hint. Without a hint, node 2 would take color 0.
  pepp::bts::UndirectedGraph edge(3);
  edge.add_edge(0, 1);
  CHECK(pepp::bts::chaitin_coloring(edge, std::vector<std::vector<u32>>{{1}, {}, {0, 1}}) == std::vector<u32>{1, 0, 1});
}
