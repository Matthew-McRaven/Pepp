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

#include <numeric>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// A directed graph over nodes numbered from zero, its successors stored in one array.
template <class Target> class VecGraph {
public:
  VecGraph() = default;
  // Takes (node, successor) pairs, and successors() keeps their order.
  // Throws std::out_of_range if the source of an edge is not less than the node count.
  VecGraph(std::size_t nodes, std::span<const std::pair<u32, Target>> edges);
  std::size_t size() const noexcept { return _offsets.empty() ? 0 : _offsets.size() - 1; }
  // Returns the successors of a node. Throws std::out_of_range if the graph has no node with that number.
  std::span<const Target> successors(u32 node) const;

private:
  std::vector<Target> _targets;
  // The successors of node n are _targets[_offsets[n], _offsets[n + 1]).
  std::vector<u32> _offsets;
};

template <class Target>
VecGraph<Target>::VecGraph(std::size_t nodes, std::span<const std::pair<u32, Target>> edges) : _offsets(nodes + 1) {
  for (const auto &[node, _] : edges) {
    if (node >= nodes) throw std::out_of_range("VecGraph: an edge source is out of range");
    ++_offsets[node];
  }
  // Turn each node's count into the end of its successors in _targets.
  std::partial_sum(_offsets.begin(), _offsets.end(), _offsets.begin());
  _targets.resize(edges.size());
  // Fill _targets backwards to keep the edge order and leave each offset at its node's first successor.
  for (const auto &[node, target] : edges | std::views::reverse) _targets[--_offsets[node]] = target;
}

template <class Target> std::span<const Target> VecGraph<Target>::successors(u32 node) const {
  if (node >= size()) throw std::out_of_range("VecGraph: a node is out of range");
  const u32 begin = _offsets[node], end = _offsets[node + 1];
  return std::span(_targets).subspan(begin, end - begin);
}

} // namespace pepp::bts
