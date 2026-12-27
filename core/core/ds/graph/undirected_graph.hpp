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
#pragma once

#include <algorithm>
#include <span>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// An undirected graph over nodes numbered from zero. Takes edges one at a time, unlike VecGraph.
class UndirectedGraph {
public:
  explicit UndirectedGraph(std::size_t nodes) : _neighbors(nodes) {}

  std::size_t size() const noexcept { return _neighbors.size(); }

  // add_edge(), has_edge() and neighbors() throw std::out_of_range for a node not below size().

  // Ignores an edge already present, and an edge from a node to itself.
  void add_edge(u32 a, u32 b) {
    // Look up both nodes before changing either.
    std::vector<u32> &of_a = _neighbors.at(a), &of_b = _neighbors.at(b);
    if (a == b) return;
    insert(of_a, b);
    insert(of_b, a);
  }

  bool has_edge(u32 a, u32 b) const {
    const std::vector<u32> &of_a = _neighbors.at(a), &of_b = _neighbors.at(b);
    // Both lists record the edge, so search the shorter one.
    return of_a.size() < of_b.size() ? std::ranges::binary_search(of_a, b) : std::ranges::binary_search(of_b, a);
  }

  // Returns the node's neighbors in increasing order. A later add_edge() invalidates the span.
  std::span<const u32> neighbors(u32 node) const { return _neighbors.at(node); }

private:
  // Inserts a node into a sorted list if absent.
  static void insert(std::vector<u32> &list, u32 node) {
    const auto at = std::ranges::lower_bound(list, node);
    if (at == list.end() || *at != node) list.insert(at, node);
  }

  // Indexed by node. Each list is sorted and has no repeats.
  std::vector<std::vector<u32>> _neighbors;
};

} // namespace pepp::bts
