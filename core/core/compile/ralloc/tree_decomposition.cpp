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

namespace {
// Adds a vertex to a bag that lacks it, keeping the bag sorted.
void insert_sorted(std::vector<u32> &bag, u32 vertex) { bag.insert(std::ranges::lower_bound(bag, vertex), vertex); }
} // namespace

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
    insert_sorted(bag, vertex);
    ret.nodes.push_back({std::move(bag), {}});
  }
  return ret;
}

TreeDecomposition build_nice_tree_decomposition(const TreeDecomposition &tree) {
  // A node not yet added to the nice tree.
  struct Pending {
    u32 parent;
    std::vector<u32> bag;
    // Indices into the input tree's nodes. Their subtrees go below this node.
    std::span<const u32> subtrees;
  };
  TreeDecomposition ret;
  std::vector<Pending> stack{{0, {}, tree.nodes.at(0).children}};
  while (!stack.empty()) {
    Pending pending = std::move(stack.back());
    stack.pop_back();
    const auto index = static_cast<u32>(ret.nodes.size());
    if (index != 0) ret.nodes[pending.parent].children.push_back(index);
    // Merge each only child with the same bag into this node, since a nice node with one child must change the bag.
    while (pending.subtrees.size() == 1 && tree.nodes[pending.subtrees.front()].bag == pending.bag)
      pending.subtrees = tree.nodes[pending.subtrees.front()].children;

    const std::span<const u32> target =
        pending.subtrees.empty() ? std::span<const u32>{} : tree.nodes[pending.subtrees.front()].bag;
    const auto not_in_target = [&](u32 vertex) { return !std::ranges::binary_search(target, vertex); };
    const auto not_in_bag = [&](u32 vertex) { return !std::ranges::binary_search(pending.bag, vertex); };
    auto highest_first = target | std::views::reverse;
    if (pending.subtrees.size() > 1) {
      // A join. Push the first subtree last, so that the loop numbers its nodes first.
      stack.push_back({index, pending.bag, pending.subtrees.subspan(1)});
      stack.push_back({index, pending.bag, pending.subtrees.first(1)});
    } else if (const auto dropped = std::ranges::find_if(pending.bag, not_in_target); dropped != pending.bag.end()) {
      // Drop vertices before adding any, so that no bag is larger than the input tree's largest.
      std::vector<u32> bag = pending.bag;
      std::erase(bag, *dropped);
      stack.push_back({index, std::move(bag), pending.subtrees});
    } else if (const auto added = std::ranges::find_if(highest_first, not_in_bag); added != highest_first.end()) {
      std::vector<u32> bag = pending.bag;
      insert_sorted(bag, *added);
      stack.push_back({index, std::move(bag), pending.subtrees});
    }
    ret.nodes.push_back({std::move(pending.bag), {}});
  }
  return ret;
}

} // namespace pepp::tc::ralloc
