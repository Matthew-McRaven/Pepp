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
#include <cstddef>
#include <functional>
#include <ranges>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/ds/hash/splitmix64.hpp"
#include "core/integers.h"

namespace pepp {

// A trie counting the prefixes of the added sequences. T must be default-constructible, copyable, comparable with
// == and <, and hashable by std::hash.
template <typename T> class PrefixHistogram {
public:
  struct Sequence {
    std::vector<T> elements;
    u64 count;
    bool operator==(const Sequence &) const = default;
  };

  template <std::ranges::input_range R> void add(R &&sequence) {
    u32 node = 0;
    for (const T &element : sequence) {
      node = add_child(node, element);
      ++_nodes[node].count;
    }
  }

  // Returns the prefixes of one length, by descending count and then in ascending element order.
  std::vector<Sequence> sequences(u32 length) const {
    std::vector<Sequence> ret;
    for (const Node &node : _nodes | std::views::drop(1)) {
      if (node.length != length) continue;
      Sequence sequence{std::vector<T>(length), node.count};
      const Node *prefix = &node;
      for (u32 i = length; i > 0; --i, prefix = &_nodes[prefix->parent]) sequence.elements[i - 1] = prefix->element;
      ret.push_back(std::move(sequence));
    }
    std::ranges::sort(ret, [](const Sequence &lhs, const Sequence &rhs) {
      return lhs.count != rhs.count ? lhs.count > rhs.count : lhs.elements < rhs.elements;
    });
    return ret;
  }

private:
  struct Node {
    u64 count = 0;
    u32 parent = 0;
    u32 length = 0;
    T element{};
  };

  struct Edge {
    u32 parent;
    T element;
    bool operator==(const Edge &) const = default;
  };

  struct EdgeHash {
    std::size_t operator()(const Edge &edge) const { return splitmix64(edge.parent) ^ std::hash<T>{}(edge.element); }
  };

  // Returns the child for an element, adding it if absent.
  u32 add_child(u32 parent, const T &element) {
    const auto [found, added] = _children.try_emplace(Edge{parent, element}, static_cast<u32>(_nodes.size()));
    if (added) _nodes.push_back(Node{.parent = parent, .length = _nodes[parent].length + 1, .element = element});
    return found->second;
  }

  // Node 0 is the root, for the empty prefix.
  std::vector<Node> _nodes{Node{}};
  std::unordered_map<Edge, u32, EdgeHash> _children;
};

} // namespace pepp
