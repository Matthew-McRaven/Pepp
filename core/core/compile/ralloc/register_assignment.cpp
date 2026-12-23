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
 * Portions of this file are derived from SDCC's SDCCralloc.hpp under the GNU General Public License, version 2 or
 * later.
 *
 * Philipp Klaus Krause, philipp@informatik.uni-frankfurt.de, pkk@spth.de, 2010 - 2013
 *
 * (c) 2010-2012 Goethe-Universität Frankfurt
 */

#include "core/compile/ralloc/register_assignment.hpp"
#include <algorithm>
#include <cmath>
#include <compare>
#include <iterator>
#include <map>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <utility>
#include "core/compile/ralloc/elimination_ordering.hpp"
#include "core/compile/ralloc/tree_decomposition.hpp"

namespace pepp::tc::ralloc {

namespace {
// A candidate register assignment for the subtree of a node.
struct Assignment {
  // The cost sums only the vertices forgotten in the subtree.
  RegisterAssignment partial;
  // Indexed by position in the node's bag.
  std::vector<float> bag_costs;
};

// The candidates at a node.
struct AssignmentList {
  // The variables alive at some vertex of the node's bag, in increasing order.
  std::vector<u32> variables;
  // The first candidate places every listed variable in memory, and drop_worst_assignments() relies on that placement.
  std::vector<Assignment> assignments;
  // False once drop_worst_assignments() drops a candidate in this node's subtree.
  bool optimal = true;
};

// Orders two candidates by the registers of the variables.
std::strong_ordering compare_registers(const Assignment &a, const Assignment &b, std::span<const u32> variables,
                                       std::span<const ssa::TmpID> tmps) {
  for (const u32 variable : variables) {
    const u32 tmp = tmps[variable].value;
    if (const auto order = a.partial.registers[tmp] <=> b.partial.registers[tmp]; order != 0) return order;
  }
  return std::strong_ordering::equal;
}

// Returns the list of a leaf, with one candidate placing every temporary in memory.
AssignmentList leaf(std::size_t tmp_count) { return {{}, {Assignment{{std::vector<RegisterID>(tmp_count)}, {}}}}; }

// Keeps at most the given number of candidates, starting with the first one and then the cheapest of the rest.
void drop_worst_assignments(AssignmentList &list, std::size_t max_kept) {
  if (list.assignments.size() <= max_kept) return;
  const auto cost_so_far = [](const Assignment &assignment) {
    return std::accumulate(assignment.bag_costs.begin(), assignment.bag_costs.end(), assignment.partial.cost);
  };
  // Leave the first candidate in place. It has every variable in memory, so the cost function accepts it at later
  // vertices. As in forget(), use a stable sort.
  std::ranges::stable_sort(list.assignments | std::views::drop(1), {}, cost_so_far);
  list.assignments.erase(list.assignments.begin() + max_kept, list.assignments.end());
  list.optimal = false;
}

// Turns a child's list into its parent's, whose bag adds a vertex. Takes the vertex's position in the parent's bag.
void introduce(AssignmentList &list, u32 vertex, std::size_t position, const ConflictGraph &conflicts,
               u8 register_count, const std::function<float(u32, std::span<const RegisterID>)> &cost,
               std::size_t max_assignments) {
  // Adding a variable multiplies the number of candidates by at most this, one for memory and one for each register.
  const std::size_t growth = register_count + std::size_t{1};
  for (const u32 variable : conflicts.alive.successors(vertex)) {
    if (std::ranges::binary_search(list.variables, variable)) continue;
    if (list.assignments.size() * growth > max_assignments)
      drop_worst_assignments(list, std::max<std::size_t>(1, max_assignments / growth));
    // Each candidate already has the variable in memory. Also append one copy per register unused by conflicting
    // variables.
    const std::size_t count = list.assignments.size();
    for (std::size_t i = 0; i < count; ++i) {
      for (u32 number = 1; number <= register_count; ++number) {
        const RegisterID id{static_cast<u8>(number)};
        const auto blocks_register = [&](u32 other) {
          return list.assignments[i].partial.registers[conflicts.tmps[other].value] == id &&
                 conflicts.graph.has_edge(variable, other);
        };
        if (std::ranges::none_of(list.variables, blocks_register)) {
          Assignment copy = list.assignments[i];
          copy.partial.registers[conflicts.tmps[variable].value] = id;
          list.assignments.push_back(std::move(copy));
        }
      }
    }
    list.variables.insert(std::ranges::lower_bound(list.variables, variable), variable);
  }

  // Compute the cost here, so that later introductions copy only usable candidates. The cost must depend only on the
  // registers of the variables alive at the vertex, so candidates that agree on those registers share one call.
  const std::span<const u32> alive = conflicts.alive.successors(vertex);
  const auto less = [&](std::size_t a, std::size_t b) {
    return compare_registers(list.assignments[a], list.assignments[b], alive, conflicts.tmps) < 0;
  };
  // Maps a candidate's index to its cost, with one entry for each choice of registers for the alive variables.
  std::map<std::size_t, float, decltype(less)> choice_costs(less);
  for (std::size_t i = 0; i < list.assignments.size(); ++i) {
    Assignment &assignment = list.assignments[i];
    auto found = choice_costs.find(i);
    if (found == choice_costs.end()) found = choice_costs.emplace(i, cost(vertex, assignment.partial.registers)).first;
    assignment.bag_costs.insert(assignment.bag_costs.begin() + position, found->second);
  }
  std::erase_if(list.assignments,
                [&](const Assignment &assignment) { return std::isinf(assignment.bag_costs[position]); });
}

// Turns a child's list into its parent's, whose bag drops a vertex. Takes the vertex's position in the child's bag and
// the variables alive in the parent's bag.
void forget(AssignmentList &list, std::size_t position, std::vector<u32> variables, std::span<const ssa::TmpID> tmps) {
  // Add each vertex's cost at its single forget node, so that a join can sum the totals of its children. SDCC instead
  // adds it on introduction and subtracts the double count at joins.
  for (Assignment &assignment : list.assignments) {
    assignment.partial.cost += assignment.bag_costs[position];
    assignment.bag_costs.erase(assignment.bag_costs.begin() + position);
  }
  list.variables = std::move(variables);

  // Keep the cheapest candidate for each choice of registers for the remaining variables. Use a stable sort, since the
  // order of ties from an unstable sort differs between standard libraries.
  std::ranges::stable_sort(list.assignments, [&](const Assignment &a, const Assignment &b) {
    const auto order = compare_registers(a, b, list.variables, tmps);
    return order < 0 || (order == 0 && a.partial.cost < b.partial.cost);
  });
  const auto tail = std::ranges::unique(list.assignments, [&](const Assignment &a, const Assignment &b) {
    return compare_registers(a, b, list.variables, tmps) == 0;
  });
  list.assignments.erase(tail.begin(), tail.end());
}

// Keeps the candidates on which both children of a join agree, and sums their two costs.
void join(AssignmentList &list, AssignmentList other, std::span<const ssa::TmpID> tmps) {
  const auto less = [&](const Assignment &a, const Assignment &b) {
    return compare_registers(a, b, list.variables, tmps) < 0;
  };
  std::ranges::stable_sort(list.assignments, less);
  std::ranges::stable_sort(other.assignments, less);

  std::vector<Assignment> joined;
  for (auto a = list.assignments.begin(), b = other.assignments.begin();
       a != list.assignments.end() && b != other.assignments.end();) {
    if (less(*a, *b)) ++a;
    else if (less(*b, *a)) ++b;
    else {
      a->partial.cost += b->partial.cost;
      // A variable outside the bag is alive in only one child's subtree, so take its register from that child.
      std::ranges::transform(a->partial.registers, b->partial.registers, a->partial.registers.begin(),
                             [](RegisterID x, RegisterID y) { return x ? x : y; });
      joined.push_back(std::move(*a));
      ++a, ++b;
    }
  }
  list.assignments = std::move(joined);
  list.optimal = list.optimal && other.optimal;
}

// Returns the variables alive at some vertex of the bag, in increasing order.
std::vector<u32> bag_variables(const ConflictGraph &conflicts, std::span<const u32> bag) {
  std::vector<u32> ret;
  for (const u32 vertex : bag) std::ranges::copy(conflicts.alive.successors(vertex), std::back_inserter(ret));
  std::ranges::sort(ret);
  ret.erase(std::ranges::unique(ret).begin(), ret.end());
  return ret;
}
} // namespace

RegisterAssignment assign_registers(const ssa::Function &fn, const InstructionCFG &cfg, const ConflictGraph &conflicts,
                                    u8 register_count,
                                    const std::function<float(u32 vertex, std::span<const RegisterID> registers)> &cost,
                                    std::size_t max_assignments) {
  const TreeDecomposition tree =
      build_nice_tree_decomposition(build_tree_decomposition(cfg.graph, thorup_elimination_ordering(cfg.graph)));

  // A stack of lists, one for each visited subtree with an unvisited parent.
  std::vector<AssignmentList> lists;
  // Walk the nodes backward, since every node precedes its children.
  for (const TreeDecomposition::Node &node : tree.nodes | std::views::reverse) {
    if (node.children.empty()) lists.push_back(leaf(fn.tmps.size()));
    else if (node.children.size() == 1) {
      const std::vector<u32> &child_bag = tree.nodes[node.children.front()].bag;
      const bool introduces = node.bag.size() > child_bag.size();
      const std::vector<u32> &larger = introduces ? node.bag : child_bag;
      const std::vector<u32> &smaller = introduces ? child_bag : node.bag;
      // The bags differ by one vertex.
      const auto at = std::ranges::mismatch(larger, smaller).in1;
      const auto position = static_cast<std::size_t>(at - larger.begin());
      if (introduces) introduce(lists.back(), *at, position, conflicts, register_count, cost, max_assignments);
      else forget(lists.back(), position, bag_variables(conflicts, node.bag), conflicts.tmps);
    } else {
      // build_nice_tree_decomposition numbers nodes depth first, so the last two lists belong to the two children.
      AssignmentList other = std::move(lists.back());
      lists.pop_back();
      join(lists.back(), std::move(other), conflicts.tmps);
    }
  }

  // The root's bag is empty, so its list holds at most one candidate.
  AssignmentList &root = lists.back();
  if (root.assignments.empty()) throw std::logic_error("assign_registers: the cost function rejects every assignment");
  RegisterAssignment ret = std::move(root.assignments.front().partial);
  ret.optimal = root.optimal;
  return ret;
}

} // namespace pepp::tc::ralloc
