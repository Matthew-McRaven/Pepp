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
#include <utility>
#include <vector>
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::bts {

// Returns a graph from each strongly connected component to its nodes (Tarjan 1972). Component numbers follow reverse
// topological order, so an input edge between two components goes from the higher number to the lower. Throws
// std::out_of_range if a successor is not less than the node count.
inline VecGraph<u32> strongly_connected_components(const VecGraph<u32> &graph) {
  // Tarjan's NUMBER and LOWLINK, indexed by node. NUMBER 0 marks an unvisited node.
  std::vector<u32> numbers(graph.size()), lowlinks(graph.size());
  std::vector<bool> on_stack(graph.size());
  // The visited nodes not yet in a component.
  std::vector<u32> stack;
  // (component, node) pairs.
  std::vector<std::pair<u32, u32>> members;
  u32 visit_count = 0, component_count = 0;
  struct Step {
    u32 node;
    std::size_t next = 0;
  };
  // The depth-first search path. Recursion would overflow the call stack on a long chain of edges.
  std::vector<Step> path;
  for (u32 root = 0; root < graph.size(); ++root) {
    if (!numbers[root]) path.push_back({root});
    while (!path.empty()) {
      auto &[node, next] = path.back();
      if (!numbers[node]) {
        numbers[node] = lowlinks[node] = ++visit_count;
        stack.push_back(node);
        on_stack[node] = true;
      }
      if (const auto successors = graph.successors(node); next < successors.size()) {
        const u32 to = successors[next++];
        if (!numbers.at(to)) path.push_back({to});
        else if (on_stack[to]) lowlinks[node] = std::min(lowlinks[node], numbers[to]);
      } else {
        const u32 finished = node;
        path.pop_back();
        if (!path.empty()) lowlinks[path.back().node] = std::min(lowlinks[path.back().node], lowlinks[finished]);
        // The node is the root of a component, which also holds every node above it on the stack.
        if (lowlinks[finished] == numbers[finished]) {
          u32 member = 0;
          do {
            member = stack.back();
            stack.pop_back();
            on_stack[member] = false;
            members.emplace_back(component_count, member);
          } while (member != finished);
          ++component_count;
        }
      }
    }
  }
  return VecGraph<u32>(component_count, members);
}

} // namespace pepp::bts
