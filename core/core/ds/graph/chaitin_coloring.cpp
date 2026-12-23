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

#include "core/ds/graph/chaitin_coloring.hpp"
#include <algorithm>
#include <limits>

namespace pepp {

namespace {
// Removes a node with the fewest neighbors left until none remains, taking the lowest node number on a tie. Returns the
// nodes in the reverse order of removal.
std::vector<u32> chaitin_ordering(const UndirectedGraph &graph) {
  constexpr std::size_t removed = std::numeric_limits<std::size_t>::max();
  // Indexed by node. The number of neighbors left, or the value marking a removed node.
  std::vector<std::size_t> degrees(graph.size());
  for (u32 node = 0; node < graph.size(); ++node) degrees[node] = graph.neighbors(node).size();

  std::vector<u32> ret;
  while (ret.size() < graph.size()) {
    const auto node = static_cast<u32>(std::ranges::min_element(degrees) - degrees.begin());
    ret.push_back(node);
    degrees[node] = removed;
    for (const u32 neighbor : graph.neighbors(node))
      if (degrees[neighbor] != removed) --degrees[neighbor];
  }
  std::ranges::reverse(ret);
  return ret;
}
} // namespace

std::vector<u32> chaitin_coloring(const UndirectedGraph &graph) {
  // A node without a color yet holds the largest value, which no node takes.
  std::vector<u32> ret(graph.size(), std::numeric_limits<u32>::max());
  for (const u32 node : chaitin_ordering(graph)) {
    // Indexed by color. A node with n neighbors takes a color of at most n.
    std::vector<bool> taken(graph.neighbors(node).size() + 1);
    for (const u32 neighbor : graph.neighbors(node))
      if (ret[neighbor] < taken.size()) taken[ret[neighbor]] = true;
    ret[node] = static_cast<u32>(std::find(taken.begin(), taken.end(), false) - taken.begin());
  }
  return ret;
}

} // namespace pepp
