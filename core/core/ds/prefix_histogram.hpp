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
#include <functional>
#include <iterator>
#include <ranges>
#include <unordered_map>
#include <vector>
#include "core/ds/hash/splitmix64.hpp"
#include "core/integers.h"

namespace pepp::bts {

// A trie counting the prefixes of the added sequences. T must be default-constructible, copyable, comparable with
// ==, and hashable by std::hash.
template <typename T> class PrefixHistogram {
  struct Node {
    u64 count = 0;
    u32 parent = 0;
    u32 length = 0;
    T element{};
  };

public:
  class ElementsIterator {
  public:
    using iterator_concept = std::forward_iterator_tag;
    using value_type = T;
    using difference_type = std::ptrdiff_t;

    ElementsIterator() = default;
    ElementsIterator(const Node *root, const Node *current) noexcept : _root(root), _current(current) {}
    const T &operator*() const noexcept { return _current->element; }
    ElementsIterator &operator++() noexcept {
      _current = _root + _current->parent;
      return *this;
    }
    ElementsIterator operator++(int) noexcept {
      ElementsIterator ret = *this;
      ++*this;
      return ret;
    }
    bool operator==(std::default_sentinel_t) const noexcept { return _current == _root; }
    bool operator==(const ElementsIterator &other) const noexcept { return _current == other._current; }

  private:
    const Node *_root = nullptr;
    const Node *_current = nullptr;
  };

  class Sequence {
  public:
    Sequence(const Node *root, const Node *last) noexcept : _root(root), _last(last) {}
    u64 count() const noexcept { return _last->count; }
    // Returns a view of the elements from last to first.
    auto elements() const noexcept {
      return std::ranges::subrange(ElementsIterator(_root, _last), std::default_sentinel);
    }

  private:
    const Node *_root;
    // The node of the last element.
    const Node *_last;
  };

  template <std::ranges::input_range R> void add(R &&sequence) {
    u32 node = 0;
    for (const T &element : sequence) {
      node = add_child(node, element);
      ++_nodes[node].count;
    }
  }

  // Returns a view of the prefixes of one length, oldest first. The next add() invalidates the view and its sequences.
  auto sequences(u32 length) const {
    const auto has_length = [length](const Node &node) { return node.length == length; };
    const auto to_sequence = [root = _nodes.data()](const Node &node) { return Sequence(root, &node); };
    return _nodes | std::views::drop(1) | std::views::filter(has_length) | std::views::transform(to_sequence);
  }

  u64 total_count(u32 length) const {
    u64 total = 0;
    for (const auto &sequence : sequences(length)) total += sequence.count();
    return total;
  }

private:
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

} // namespace pepp::bts
