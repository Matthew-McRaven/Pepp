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
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <utility>
#include "core/compile/ralloc/elimination_ordering.hpp"
#include "core/compile/ralloc/tree_decomposition.hpp"

namespace pepp::tc::ralloc {

namespace {
// The candidate register assignments for the subtree of a node, one in each row of two arrays.
struct AssignmentList {
  // The variables alive at some vertex of the node's bag, in increasing order.
  std::vector<u32> variables;
  // Rows of registers indexed by variable. drop_worst_assignments() needs all listed variables in memory in row 0.
  std::vector<RegisterID> registers;
  // A row holds cost_count costs. The first sums only the vertices forgotten in the subtree, and each later one is the
  // cost of one vertex in the node's bag, in bag order.
  std::vector<float> costs;
  std::size_t size = 0;
  std::size_t variable_count = 0;
  std::size_t cost_count = 1;
  // False once drop_worst_assignments() drops a candidate in this node's subtree.
  bool optimal = true;

  // Returns a row's registers.
  std::span<RegisterID> register_row(std::size_t row) {
    return std::span(registers).subspan(row * variable_count, variable_count);
  }
  // Returns a row's costs.
  std::span<float> cost_row(std::size_t row) { return std::span(costs).subspan(row * cost_count, cost_count); }
  // Removes every row, keeping the memory.
  void clear_rows(std::size_t new_cost_count) {
    registers.clear();
    costs.clear();
    size = 0;
    cost_count = new_cost_count;
  }
  // Appends a row holding another list's registers. Callers must then append the row's costs.
  void append_registers(std::span<const RegisterID> row) {
    registers.insert(registers.end(), row.begin(), row.end());
    ++size;
  }
  // Appends to the costs of the last row.
  void append_costs(std::span<const float> values) { costs.insert(costs.end(), values.begin(), values.end()); }
  // Appends a copy of another list's row. Both lists must have the same number of costs in a row.
  void append_row(AssignmentList &from, std::size_t row) {
    append_registers(from.register_row(row));
    append_costs(from.cost_row(row));
  }
  // Appends every row of another list. Both lists must have the same number of costs in a row.
  void append_rows(const AssignmentList &from) {
    registers.insert(registers.end(), from.registers.begin(), from.registers.end());
    append_costs(from.costs);
    size += from.size;
  }
  // Exchanges the rows of two lists, but not their variables or whether they are optimal.
  void swap_rows(AssignmentList &other) {
    registers.swap(other.registers);
    costs.swap(other.costs);
    std::swap(size, other.size);
    std::swap(cost_count, other.cost_count);
  }
};

// Memory reused by the steps of assign_registers().
struct Spare {
  // Collects the rows built by a step, which then swaps them with its list or appends them to it.
  AssignmentList list;
  // Row numbers to sort. Only join() uses other_rows.
  std::vector<std::size_t> rows, other_rows;
  // Receives the row numbers in each pass of sort_rows().
  std::vector<std::size_t> sorted_rows;
  // The next position in sorted_rows for each register, indexed by RegisterID.
  std::vector<std::size_t> next_positions;
  // The introduced vertex's cost for each row, indexed by row number.
  std::vector<float> vertex_costs;
  // The sum of each row's costs, indexed by row number. Only drop_worst_assignments() uses it.
  std::vector<float> total_costs;
  // The cost function's argument, indexed by TmpID. Places every temporary in memory between vertices.
  std::vector<RegisterID> tmp_registers;
};

// Orders two rows of registers by the registers of the variables.
std::strong_ordering compare_registers(std::span<const RegisterID> a, std::span<const RegisterID> b,
                                       std::span<const u32> variables) {
  for (const u32 variable : variables)
    if (const auto order = a[variable] <=> b[variable]; order != 0) return order;
  return std::strong_ordering::equal;
}

// Fills the vector with the row numbers below the count.
void number_rows(std::vector<std::size_t> &rows, std::size_t count) {
  rows.resize(count);
  std::iota(rows.begin(), rows.end(), std::size_t{0});
}

// Radix sorts the list's row numbers into the vector by the registers of the variables. Keeps equal rows in order.
void sort_rows(std::vector<std::size_t> &rows, AssignmentList &list, std::span<const u32> variables, Spare &spare) {
  number_rows(rows, list.size);
  spare.sorted_rows.resize(list.size);
  for (const u32 variable : variables | std::views::reverse) {
    const auto register_of = [&](std::size_t row) { return list.register_row(row)[variable].value; };
    std::ranges::fill(spare.next_positions, std::size_t{0});
    for (const std::size_t row : rows) ++spare.next_positions[register_of(row)];
    std::exclusive_scan(spare.next_positions.begin(), spare.next_positions.end(), spare.next_positions.begin(),
                        std::size_t{0});
    for (const std::size_t row : rows) spare.sorted_rows[spare.next_positions[register_of(row)]++] = row;
    rows.swap(spare.sorted_rows);
  }
}

// Resets the list to a leaf's, with one row placing every variable in memory.
void make_leaf(AssignmentList &list, std::size_t variable_count) {
  list.variables.clear();
  list.registers.assign(variable_count, RegisterID{});
  list.costs.assign(1, 0.f);
  list.size = 1;
  list.variable_count = variable_count;
  list.cost_count = 1;
  list.optimal = true;
}

// Keeps at most the given number of rows, starting with the first one and then the cheapest of the rest.
void drop_worst_assignments(AssignmentList &list, std::size_t max_kept, Spare &spare) {
  if (list.size <= max_kept) return;
  spare.total_costs.clear();
  for (std::size_t row = 0; row < list.size; ++row) {
    const std::span<const float> costs = list.cost_row(row);
    spare.total_costs.push_back(std::accumulate(costs.begin(), costs.end(), 0.f));
  }
  number_rows(spare.rows, list.size);
  // Leave the first row in place. It has every variable in memory, so the cost function accepts it at later vertices.
  // Use a stable sort, since an unstable one orders ties differently across standard libraries.
  std::ranges::stable_sort(spare.rows | std::views::drop(1), {},
                           [&](std::size_t row) { return spare.total_costs[row]; });
  spare.list.clear_rows(list.cost_count);
  for (const std::size_t row : std::span(spare.rows).first(max_kept)) spare.list.append_row(list, row);
  list.swap_rows(spare.list);
  list.optimal = false;
}

// Sets the vector to the variables alive at some vertex of the bag, in increasing order.
void set_bag_variables(std::vector<u32> &variables, const ConflictGraph &conflicts, std::span<const u32> bag) {
  variables.clear();
  for (const u32 vertex : bag) std::ranges::copy(conflicts.alive.successors(vertex), std::back_inserter(variables));
  std::ranges::sort(variables);
  variables.erase(std::ranges::unique(variables).begin(), variables.end());
}

// Turns a child's list into its parent's, whose bag adds a vertex. Takes the vertex's position in the parent's bag.
void introduce(AssignmentList &list, u32 vertex, std::size_t position, const ConflictGraph &conflicts,
               u8 register_count, const std::function<float(u32, std::span<const RegisterID>)> &cost,
               std::size_t max_assignments, Spare &spare) {
  // Adding a variable multiplies the number of candidates by at most this, one for memory and one for each register.
  const std::size_t growth = register_count + std::size_t{1};
  for (const u32 variable : conflicts.alive.successors(vertex)) {
    if (std::ranges::binary_search(list.variables, variable)) continue;
    if (list.size * growth > max_assignments)
      drop_worst_assignments(list, std::max<std::size_t>(1, max_assignments / growth), spare);
    // Each candidate already has the variable in memory. Also append one copy per register unused by conflicting
    // variables.
    spare.list.clear_rows(list.cost_count);
    for (std::size_t i = 0; i < list.size; ++i) {
      for (u32 number = 1; number <= register_count; ++number) {
        const RegisterID id{static_cast<u8>(number)};
        const auto blocks_register = [&](u32 other) {
          return list.register_row(i)[other] == id && conflicts.graph.has_edge(variable, other);
        };
        if (std::ranges::none_of(list.variables, blocks_register)) {
          spare.list.append_row(list, i);
          spare.list.register_row(spare.list.size - 1)[variable] = id;
        }
      }
    }
    list.append_rows(spare.list);
    list.variables.insert(std::ranges::lower_bound(list.variables, variable), variable);
  }

  // Compute the cost here, so that later introductions copy only usable candidates. The cost must depend only on the
  // registers of the variables alive at the vertex, so candidates that agree on those registers share one call.
  const std::span<const u32> alive = conflicts.alive.successors(vertex);
  const auto differs = [&](std::size_t a, std::size_t b) {
    return compare_registers(list.register_row(a), list.register_row(b), alive) != 0;
  };
  sort_rows(spare.rows, list, alive, spare);
  spare.vertex_costs.resize(list.size);
  float price = 0;
  for (std::size_t i = 0; i < list.size; ++i) {
    const std::size_t row = spare.rows[i];
    if (i == 0 || differs(spare.rows[i - 1], row)) {
      for (const u32 variable : alive)
        spare.tmp_registers[conflicts.tmps[variable].value] = list.register_row(row)[variable];
      price = cost(vertex, spare.tmp_registers);
    }
    spare.vertex_costs[row] = price;
  }
  for (const u32 variable : alive) spare.tmp_registers[conflicts.tmps[variable].value] = {};
  spare.list.clear_rows(list.cost_count + 1);
  for (std::size_t row = 0; row < list.size; ++row) {
    // Omit a row rejected by the cost function.
    if (std::isinf(spare.vertex_costs[row])) continue;
    const std::span<const float> costs = list.cost_row(row);
    spare.list.append_registers(list.register_row(row));
    spare.list.append_costs(costs.first(position + 1));
    spare.list.costs.push_back(spare.vertex_costs[row]);
    spare.list.append_costs(costs.subspan(position + 1));
  }
  list.swap_rows(spare.list);
}

// Turns a child's list into its parent's, whose bag drops a vertex. Takes the vertex's position in the child's bag and
// the parent's bag.
void forget(AssignmentList &list, std::size_t position, std::span<const u32> bag, const ConflictGraph &conflicts,
            Spare &spare) {
  // Add each vertex's cost at its single forget node, so that a join can sum the totals of its children. SDCC instead
  // adds it on introduction and subtracts the double count at joins.
  for (std::size_t row = 0; row < list.size; ++row) list.cost_row(row)[0] += list.cost_row(row)[position + 1];
  set_bag_variables(list.variables, conflicts, bag);

  // For each choice of registers for the remaining variables, keep the cheapest row, and the first one in a tie.
  sort_rows(spare.rows, list, list.variables, spare);
  std::size_t kept = 0;
  for (const std::size_t row : spare.rows) {
    if (kept == 0 ||
        compare_registers(list.register_row(spare.rows[kept - 1]), list.register_row(row), list.variables) != 0)
      spare.rows[kept++] = row;
    else if (list.cost_row(row)[0] < list.cost_row(spare.rows[kept - 1])[0]) spare.rows[kept - 1] = row;
  }
  spare.rows.resize(kept);

  spare.list.clear_rows(list.cost_count - 1);
  for (const std::size_t row : spare.rows) {
    const std::span<const float> costs = list.cost_row(row);
    spare.list.append_registers(list.register_row(row));
    spare.list.append_costs(costs.first(position + 1));
    spare.list.append_costs(costs.subspan(position + 2));
  }
  list.swap_rows(spare.list);
}

// Keeps the candidates on which both children of a join agree, and sums their two costs.
void join(AssignmentList &list, AssignmentList &other, Spare &spare) {
  sort_rows(spare.rows, list, list.variables, spare);
  sort_rows(spare.other_rows, other, list.variables, spare);

  spare.list.clear_rows(list.cost_count);
  for (auto a = spare.rows.begin(), b = spare.other_rows.begin();
       a != spare.rows.end() && b != spare.other_rows.end();) {
    const std::span<RegisterID> kept = list.register_row(*a);
    const auto order = compare_registers(kept, other.register_row(*b), list.variables);
    if (order < 0) ++a;
    else if (order > 0) ++b;
    else {
      // A variable outside the bag is alive in only one child's subtree, so take its register from that child.
      std::ranges::transform(kept, other.register_row(*b), kept.begin(),
                             [](RegisterID x, RegisterID y) { return x ? x : y; });
      list.cost_row(*a)[0] += other.cost_row(*b)[0];
      spare.list.append_row(list, *a);
      ++a, ++b;
    }
  }
  list.swap_rows(spare.list);
  list.optimal = list.optimal && other.optimal;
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
  // Lists consumed by joins, whose memory later leaves reuse.
  std::vector<AssignmentList> free_lists;
  const std::size_t variable_count = conflicts.tmps.size();
  Spare spare{.list = {.variable_count = variable_count},
              .next_positions = std::vector<std::size_t>(register_count + std::size_t{1}),
              .tmp_registers = std::vector<RegisterID>(fn.tmps.size())};
  // Walk the nodes backward, since every node precedes its children.
  for (const TreeDecomposition::Node &node : tree.nodes | std::views::reverse) {
    if (node.children.empty()) {
      if (free_lists.empty()) lists.emplace_back();
      else {
        lists.push_back(std::move(free_lists.back()));
        free_lists.pop_back();
      }
      make_leaf(lists.back(), variable_count);
    } else if (node.children.size() == 1) {
      const std::vector<u32> &child_bag = tree.nodes[node.children.front()].bag;
      const bool introduces = node.bag.size() > child_bag.size();
      const std::vector<u32> &larger = introduces ? node.bag : child_bag;
      const std::vector<u32> &smaller = introduces ? child_bag : node.bag;
      // The bags differ by one vertex.
      const auto at = std::ranges::mismatch(larger, smaller).in1;
      const auto position = static_cast<std::size_t>(at - larger.begin());
      if (introduces) introduce(lists.back(), *at, position, conflicts, register_count, cost, max_assignments, spare);
      else forget(lists.back(), position, node.bag, conflicts, spare);
    } else {
      // build_nice_tree_decomposition numbers nodes depth first, so the last two lists belong to the two children.
      join(lists[lists.size() - 2], lists.back(), spare);
      free_lists.push_back(std::move(lists.back()));
      lists.pop_back();
    }
  }

  // The root's bag is empty, so its list holds at most one row.
  AssignmentList &root = lists.back();
  if (root.size == 0) throw std::logic_error("assign_registers: the cost function rejects every assignment");
  std::vector<RegisterID> registers(fn.tmps.size());
  for (std::size_t i = 0; i < variable_count; ++i) registers[conflicts.tmps[i].value] = root.register_row(0)[i];
  return {.registers = std::move(registers), .cost = root.cost_row(0)[0], .optimal = root.optimal};
}

} // namespace pepp::tc::ralloc
