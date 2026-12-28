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

#include "core/compile/regalloc/tree_decomposition.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>
#include "core/compile/regalloc/elimination_ordering.hpp"

namespace {
using Node = pepp::tc::regalloc::TreeDecomposition::Node;

bool holds(const Node &node, u32 vertex) { return std::ranges::binary_search(node.bag, vertex); }

void check_decomposition(const pepp::bts::VecGraph<u32> &cfg, const std::vector<Node> &nodes) {
  REQUIRE_FALSE(nodes.empty());
  CHECK(nodes.front().bag.empty());

  // Every node but the root has one parent, which precedes it.
  std::vector<u32> parent_counts(nodes.size()), expected_counts(nodes.size(), 1);
  expected_counts.front() = 0;
  for (u32 parent = 0; parent < nodes.size(); ++parent) {
    CHECK(std::ranges::is_sorted(nodes[parent].bag));
    for (const u32 child : nodes[parent].children) {
      CHECK(child > parent);
      ++parent_counts.at(child);
    }
  }
  CHECK(parent_counts == expected_counts);

  for (u32 from = 0; from < cfg.size(); ++from)
    for (const u32 to : cfg.successors(from))
      CHECK(std::ranges::any_of(nodes, [&](const Node &node) { return holds(node, from) && holds(node, to); }));

  // The nodes holding a vertex form a forest of (nodes - edges) trees, so they are connected if that count is 1.
  for (u32 vertex = 0; vertex < cfg.size(); ++vertex) {
    std::ptrdiff_t holders = 0, holder_edges = 0;
    for (const Node &node : nodes)
      if (holds(node, vertex)) {
        ++holders;
        holder_edges += std::ranges::count_if(node.children, [&](u32 child) { return holds(nodes[child], vertex); });
      }
    CHECK(holders - holder_edges == 1);
  }
}

// Checks that each node is a leaf, introduce, forget or join node.
void check_nice(const std::vector<Node> &nodes) {
  for (const Node &node : nodes) {
    if (node.children.empty()) CHECK(node.bag.empty());
    else if (node.children.size() == 1) {
      std::vector<u32> difference;
      std::ranges::set_symmetric_difference(node.bag, nodes[node.children.front()].bag, std::back_inserter(difference));
      CHECK(difference.size() == 1);
    } else {
      CHECK(node.children.size() == 2);
      for (const u32 child : node.children) CHECK(nodes[child].bag == node.bag);
    }
  }
}

std::size_t largest_bag_size(const std::vector<Node> &nodes) {
  return std::ranges::max(nodes | std::views::transform([](const Node &node) { return node.bag.size(); }));
}
} // namespace

TEST_CASE("Tree decomposition", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::regalloc;

  // A while inside a do-while, whose ordering depends on both sets of maximal chains.
  const std::array<std::pair<u32, u32>, 7> nested_loops{{{0, 1}, {1, 2}, {1, 4}, {2, 3}, {3, 1}, {4, 0}, {4, 5}}};
  const pepp::bts::VecGraph<u32> cfg(6, nested_loops);
  const std::vector<u32> ordering = thorup_elimination_ordering(cfg);
  CHECK(ordering == std::vector<u32>{2, 3, 1, 0, 4, 5});
  const TreeDecomposition tree = build_tree_decomposition(cfg, ordering);
  const TreeDecomposition nice = build_nice_tree_decomposition(tree);
  check_decomposition(cfg, tree.nodes);
  check_decomposition(cfg, nice.nodes);
  check_nice(nice.nodes);
  // The graph has treewidth 2, so its largest bags hold three vertices.
  CHECK(largest_bag_size(tree.nodes) == 3);
  CHECK(largest_bag_size(nice.nodes) == 3);

  // No node above has three children, so write the decomposition of a star by hand.
  const std::array<std::pair<u32, u32>, 3> star{{{0, 1}, {0, 2}, {0, 3}}};
  const TreeDecomposition star_tree{{{{}, {1}}, {{0}, {2, 3, 4}}, {{0, 1}, {}}, {{0, 2}, {}}, {{0, 3}, {}}}};
  const TreeDecomposition nice_star = build_nice_tree_decomposition(star_tree);
  check_decomposition({4, star}, nice_star.nodes);
  check_nice(nice_star.nodes);

  const TreeDecomposition empty = build_tree_decomposition({}, thorup_elimination_ordering({}));
  CHECK(empty.nodes.size() == 1);
  CHECK(build_nice_tree_decomposition(empty).nodes.size() == 1);
}
