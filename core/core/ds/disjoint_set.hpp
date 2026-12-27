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

#include <cstddef>
#include <numeric>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// A partition of the numbers below size() into disjoint sets (union-find). Each number starts alone. Merging is
// transitive, so after unite(0, 1) and unite(1, 2), same(0, 2) returns true.
class DisjointSet {
public:
  explicit DisjointSet(std::size_t size) : _parent(size) { std::iota(_parent.begin(), _parent.end(), u32{0}); }

  std::size_t size() const noexcept { return _parent.size(); }

  // find(), unite() and same() throw std::out_of_range for a number not below size().

  // Returns the representative of the set holding the number.
  u32 find(u32 x) {
    // Path halving (Tarjan and van Leeuwen 1984).
    while (_parent.at(x) != x) x = _parent[x] = _parent[_parent[x]];
    return x;
  }

  // Merges the sets of two numbers, keeping the second one's representative. Returns false if they already share a set.
  bool unite(u32 a, u32 b) {
    const auto root_a = find(a), root_b = find(b);
    if (root_a == root_b) return false;
    // No union by rank, which would choose the representative by tree height instead.
    _parent[root_a] = root_b;
    return true;
  }

  bool same(u32 a, u32 b) { return find(a) == find(b); }

private:
  // Indexed by number. A representative is its own parent.
  std::vector<u32> _parent;
};

} // namespace pepp::bts
