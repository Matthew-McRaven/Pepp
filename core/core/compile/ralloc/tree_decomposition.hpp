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

#include <span>
#include <vector>
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ralloc {

// A tree decomposition of a control flow graph. We call the graph's nodes vertices, to distinguish them from the tree's
// nodes. Some bag holds both ends of each edge, and the nodes whose bags hold a given vertex form a subtree.
struct TreeDecomposition {
  struct Node {
    // In increasing order.
    std::vector<u32> bag;
    // Indices into nodes.
    std::vector<u32> children;
  };
  // The root comes first, with an empty bag, and every node comes before its children.
  std::vector<Node> nodes;
};

// The ordering must list every vertex of the graph once.
TreeDecomposition build_tree_decomposition(const VecGraph<u32> &cfg, std::span<const u32> elimination_ordering);

// Returns an equivalent nice tree decomposition (Krause, "Optimal Register Allocation in Polynomial Time", CC 2013,
// Definition 5). Each node is a leaf with an empty bag, an introduce node adding one vertex to its child's bag, a
// forget node dropping one, or a join node with two children that repeat its bag. Numbers the nodes depth first, so
// each subtree takes consecutive indices.
TreeDecomposition build_nice_tree_decomposition(const TreeDecomposition &tree);

} // namespace pepp::tc::ralloc
