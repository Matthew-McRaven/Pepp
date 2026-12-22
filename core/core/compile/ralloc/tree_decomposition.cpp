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
 *
 * Portions of this file are derived from SDCC's SDCCtree_dec.hpp under the GNU General Public License, version 2 or
 * later.
 *
 * Philipp Klaus Krause, philipp@informatik.uni-frankfurt.de, pkk@spth.de, 2010 - 2011
 *
 * (c) 2010-2011 Goethe-Universität Frankfurt
 */

#include "core/compile/ralloc/tree_decomposition.hpp"
#include <algorithm>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <utility>
#include "core/ds/graph/undirected_graph.hpp"

namespace pepp::tc::ralloc {

TreeDecomposition build_tree_decomposition(const VecGraph<u32> &cfg, std::span<const u32> elimination_ordering) {
  UndirectedGraph graph(cfg.size());
  for (u32 from = 0; from < cfg.size(); ++from)
    for (const u32 to : cfg.successors(from)) graph.add_edge(from, to);

  // Indexed by vertex. The neighbors eliminated after the vertex.
  std::vector<std::vector<u32>> later_neighbors(cfg.size());
  std::vector<bool> eliminated(cfg.size());
  for (const u32 vertex : elimination_ordering) {
    eliminated.at(vertex) = true;
    std::vector<u32> &later = later_neighbors[vertex];
    std::ranges::copy_if(graph.neighbors(vertex), std::back_inserter(later),
                         [&](u32 neighbor) { return !eliminated[neighbor]; });
    // One bag must hold all the later neighbors, so make them a clique.
    for (std::size_t i = 0; i < later.size(); ++i)
      for (const u32 other : std::span(later).subspan(i + 1)) graph.add_edge(later[i], other);
  }

  TreeDecomposition ret{{TreeDecomposition::Node{}}};
  // Walk the ordering backwards, so that one bag already holds all of each vertex's later neighbors.
  for (const u32 vertex : elimination_ordering | std::views::reverse) {
    std::vector<u32> bag = std::move(later_neighbors[vertex]);
    auto newest_first = ret.nodes | std::views::reverse;
    const auto parent = std::ranges::find_if(
        newest_first, [&](const TreeDecomposition::Node &node) { return std::ranges::includes(node.bag, bag); });
    if (parent == newest_first.end())
      throw std::logic_error("build_tree_decomposition: no bag holds the later neighbors of a vertex");
    parent->children.push_back(static_cast<u32>(ret.nodes.size()));
    bag.insert(std::ranges::lower_bound(bag, vertex), vertex);
    ret.nodes.push_back({std::move(bag), {}});
  }
  return ret;
}

} // namespace pepp::tc::ralloc
