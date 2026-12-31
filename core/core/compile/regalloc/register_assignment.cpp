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

#include "core/compile/regalloc/register_assignment.hpp"
#include <algorithm>
#include <cmath>
#include <compare>
#include <iterator>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <utility>
#include "core/compile/regalloc/elimination_ordering.hpp"
#include "core/compile/regalloc/tree_decomposition.hpp"
#include "core/ds/sorted_vector.hpp"

namespace pepp::tc::regalloc {

namespace {
// A node in a tree of the registers of variables absent from a list. A join adds one without a register.
struct RegisterEntry {
  u32 variable = 0;
  RegisterID id;
  // The indexes of both children, or 0 for none.
  u32 first = 0, second = 0;
};

// The candidate register assignments for the subtree of a node.
struct AssignmentList {
  // The variables alive at some vertex of the node's bag, in increasing order.
  std::vector<u32> variables;
  // Rows of one register per listed variable. drop_worst_assignments() needs row 0 to place every variable in memory.
  std::vector<RegisterID> registers;
  // Indexed by row. The root of the row's RegisterEntry tree, or 0 if every variable absent from the list is in memory.
  std::vector<u32> roots;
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
  void clear_rows(std::size_t new_variable_count, std::size_t new_cost_count) {
    registers.clear();
    roots.clear();
    costs.clear();
    size = 0;
    variable_count = new_variable_count;
    cost_count = new_cost_count;
  }
  // Appends to the registers of the last row.
  void append_registers(std::span<const RegisterID> values) {
    registers.insert(registers.end(), values.begin(), values.end());
  }
  // Appends to the costs of the last row.
  void append_costs(std::span<const float> values) { costs.insert(costs.end(), values.begin(), values.end()); }
  // Starts a row without registers or costs. Callers must then append them.
  void start_row(u32 root) {
    roots.push_back(root);
    ++size;
  }
  // Appends a copy of another list's row. Both lists must have the same number of registers and costs in a row.
  void append_row(AssignmentList &from, std::size_t row) {
    start_row(from.roots[row]);
    append_registers(from.register_row(row));
    append_costs(from.cost_row(row));
  }
  // Appends a copy of another list's row, inserting a register at a column. Both lists must have equal cost counts.
  void append_row(AssignmentList &from, std::size_t row, std::size_t column, RegisterID id) {
    const std::span<const RegisterID> old = from.register_row(row);
    start_row(from.roots[row]);
    append_registers(old.first(column));
    registers.push_back(id);
    append_registers(old.subspan(column));
    append_costs(from.cost_row(row));
  }
  // Exchanges the rows of two lists, but not their variables or whether they are optimal.
  void swap_rows(AssignmentList &other) {
    registers.swap(other.registers);
    roots.swap(other.roots);
    costs.swap(other.costs);
    std::swap(size, other.size);
    std::swap(variable_count, other.variable_count);
    std::swap(cost_count, other.cost_count);
  }
};

// Memory reused by the steps of assign_registers().
struct Spare {
  // Collects the rows built by a step, which then swaps them with its list.
  AssignmentList list;
  // Row numbers to sort. Only join() uses other_rows.
  std::vector<std::size_t> rows, other_rows;
  // Receives the row numbers in each pass of sort_rows().
  std::vector<std::size_t> sorted_rows;
  // The next position in sorted_rows for each register, indexed by RegisterID.
  std::vector<std::size_t> next_positions;
  // Receives the parent's variables in forget().
  std::vector<u32> variables;
  // The column of each variable to compare or keep.
  std::vector<std::size_t> columns;
  // The introduced vertex's cost for each row, indexed by row number.
  std::vector<float> vertex_costs;
  // The sum of each row's costs, indexed by row number. Only drop_worst_assignments() uses it.
  std::vector<float> total_costs;
  // The cost function's argument, indexed by TmpID. Places every temporary in memory between vertices.
  std::vector<RegisterID> tmp_registers;
};

// Returns the position of a variable in a sorted list, or of the first larger one if the list lacks it.
std::size_t column_of(std::span<const u32> listed, u32 variable) {
  return static_cast<std::size_t>(std::ranges::lower_bound(listed, variable) - listed.begin());
}

// Stores the column of each variable. The sorted list must contain every one.
void find_columns(std::vector<std::size_t> &columns, std::span<const u32> variables, std::span<const u32> listed) {
  columns.clear();
  for (const u32 variable : variables) columns.push_back(column_of(listed, variable));
}

// Compares two rows lexicographically over the columns.
std::strong_ordering compare_registers(std::span<const RegisterID> a, std::span<const RegisterID> b,
                                       std::span<const std::size_t> columns) {
  for (const std::size_t column : columns)
    if (const auto order = a[column] <=> b[column]; order != 0) return order;
  return std::strong_ordering::equal;
}

// Fills the vector with the row or column numbers below the count.
void number_from_zero(std::vector<std::size_t> &numbers, std::size_t count) {
  numbers.resize(count);
  std::iota(numbers.begin(), numbers.end(), std::size_t{0});
}

// Radix sorts the list's row numbers into the vector by the registers in the columns. Keeps equal rows in order.
void sort_rows(std::vector<std::size_t> &rows, AssignmentList &list, std::span<const std::size_t> columns,
               Spare &spare) {
  number_from_zero(rows, list.size);
  spare.sorted_rows.resize(list.size);
  for (const std::size_t column : columns | std::views::reverse) {
    const auto register_of = [&](std::size_t row) { return list.register_row(row)[column].value; };
    std::ranges::fill(spare.next_positions, std::size_t{0});
    for (const std::size_t row : rows) ++spare.next_positions[register_of(row)];
    std::exclusive_scan(spare.next_positions.begin(), spare.next_positions.end(), spare.next_positions.begin(),
                        std::size_t{0});
    for (const std::size_t row : rows) spare.sorted_rows[spare.next_positions[register_of(row)]++] = row;
    rows.swap(spare.sorted_rows);
  }
}

// Resets the list to a leaf's, with one row and no variables.
void make_leaf(AssignmentList &list) {
  list.variables.clear();
  list.clear_rows(0, 1);
  list.start_row(0);
  list.costs.push_back(0);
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
  number_from_zero(spare.rows, list.size);
  // Leave the first row in place. It has every variable in memory, so the cost function accepts it at later vertices.
  // Use a stable sort, since an unstable one orders ties differently across standard libraries.
  std::ranges::stable_sort(spare.rows | std::views::drop(1), {},
                           [&](std::size_t row) { return spare.total_costs[row]; });
  spare.list.clear_rows(list.variable_count, list.cost_count);
  for (const std::size_t row : std::span(spare.rows).first(max_kept)) spare.list.append_row(list, row);
  list.swap_rows(spare.list);
  list.optimal = false;
}

// Sets the vector to the variables alive at some vertex of the bag, in increasing order.
void set_bag_variables(std::vector<u32> &variables, const ConflictGraph &conflicts, std::span<const u32> bag) {
  variables.clear();
  for (const u32 vertex : bag) std::ranges::copy(conflicts.alive.successors(vertex), std::back_inserter(variables));
  bts::sort_unique(variables);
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
    const std::size_t column = column_of(list.variables, variable);
    // Copy each candidate with the variable in memory, then once per register unused by conflicting variables.
    spare.list.clear_rows(list.variable_count + 1, list.cost_count);
    for (std::size_t i = 0; i < list.size; ++i) spare.list.append_row(list, i, column, {});
    for (std::size_t i = 0; i < list.size; ++i) {
      const std::span<const RegisterID> registers = list.register_row(i);
      for (u32 number = 1; number <= register_count; ++number) {
        const RegisterID id{static_cast<u8>(number)};
        const auto blocks_register = [&](std::size_t other_column) {
          return registers[other_column] == id && conflicts.graph.has_edge(variable, list.variables[other_column]);
        };
        if (std::ranges::none_of(std::views::iota(std::size_t{0}, registers.size()), blocks_register))
          spare.list.append_row(list, i, column, id);
      }
    }
    list.swap_rows(spare.list);
    list.variables.insert(list.variables.begin() + column, variable);
  }

  // Compute the cost here, so that later introductions copy only valid candidates. The cost must depend only on the
  // registers of the variables alive at the vertex, so candidates that agree on those registers share one call.
  const std::span<const u32> alive = conflicts.alive.successors(vertex);
  find_columns(spare.columns, alive, list.variables);
  const auto differs = [&](std::size_t a, std::size_t b) {
    return compare_registers(list.register_row(a), list.register_row(b), spare.columns) != 0;
  };
  sort_rows(spare.rows, list, spare.columns, spare);
  spare.vertex_costs.resize(list.size);
  float vertex_cost = 0;
  for (std::size_t i = 0; i < list.size; ++i) {
    const std::size_t row = spare.rows[i];
    if (i == 0 || differs(spare.rows[i - 1], row)) {
      for (std::size_t j = 0; j < alive.size(); ++j)
        spare.tmp_registers[conflicts.tmps[alive[j]].value] = list.register_row(row)[spare.columns[j]];
      vertex_cost = cost(vertex, spare.tmp_registers);
    }
    spare.vertex_costs[row] = vertex_cost;
  }
  for (const u32 variable : alive) spare.tmp_registers[conflicts.tmps[variable].value] = {};
  spare.list.clear_rows(list.variable_count, list.cost_count + 1);
  for (std::size_t row = 0; row < list.size; ++row) {
    // Omit a row rejected by the cost function.
    if (std::isinf(spare.vertex_costs[row])) continue;
    const std::span<const float> costs = list.cost_row(row);
    spare.list.start_row(list.roots[row]);
    spare.list.append_registers(list.register_row(row));
    spare.list.append_costs(costs.first(position + 1));
    spare.list.costs.push_back(spare.vertex_costs[row]);
    spare.list.append_costs(costs.subspan(position + 1));
  }
  list.swap_rows(spare.list);
}

// Returns the index of the new entry.
u32 append_entry(std::vector<RegisterEntry> &entries, const RegisterEntry &entry) {
  entries.push_back(entry);
  return static_cast<u32>(entries.size() - 1);
}

// Turns a child's list into its parent's, whose bag drops a vertex. Takes the vertex's position in the child's bag and
// the parent's bag.
void forget(AssignmentList &list, std::size_t position, std::span<const u32> bag, const ConflictGraph &conflicts,
            std::vector<RegisterEntry> &entries, Spare &spare) {
  // Add each vertex's cost at its single forget node, so that a join can sum the totals of its children. SDCC instead
  // adds it on introduction and subtracts the double count at joins.
  for (std::size_t row = 0; row < list.size; ++row) list.cost_row(row)[0] += list.cost_row(row)[position + 1];
  set_bag_variables(spare.variables, conflicts, bag);
  find_columns(spare.columns, spare.variables, list.variables);

  // For each choice of registers for the remaining variables, keep the cheapest row, and the first one in a tie.
  sort_rows(spare.rows, list, spare.columns, spare);
  std::size_t kept = 0;
  for (const std::size_t row : spare.rows) {
    if (kept == 0 ||
        compare_registers(list.register_row(spare.rows[kept - 1]), list.register_row(row), spare.columns) != 0)
      spare.rows[kept++] = row;
    else if (list.cost_row(row)[0] < list.cost_row(spare.rows[kept - 1])[0]) spare.rows[kept - 1] = row;
  }
  spare.rows.resize(kept);

  spare.list.clear_rows(spare.variables.size(), list.cost_count - 1);
  for (const std::size_t row : spare.rows) {
    const std::span<const RegisterID> registers = list.register_row(row);
    const std::span<const float> costs = list.cost_row(row);
    u32 root = list.roots[row];
    for (std::size_t column = 0, next = 0; column < registers.size(); ++column)
      if (next < spare.columns.size() && spare.columns[next] == column) {
        spare.list.registers.push_back(registers[column]);
        ++next;
      } else if (registers[column])
        root = append_entry(entries, {.variable = list.variables[column], .id = registers[column], .first = root});
    spare.list.start_row(root);
    spare.list.append_costs(costs.first(position + 1));
    spare.list.append_costs(costs.subspan(position + 2));
  }
  list.swap_rows(spare.list);
  list.variables.swap(spare.variables);
}

// Keeps the candidates on which both children of a join agree, and sums their two costs.
void join(AssignmentList &list, AssignmentList &other, std::vector<RegisterEntry> &entries, Spare &spare) {
  number_from_zero(spare.columns, list.variable_count);
  sort_rows(spare.rows, list, spare.columns, spare);
  sort_rows(spare.other_rows, other, spare.columns, spare);

  spare.list.clear_rows(list.variable_count, list.cost_count);
  for (auto a = spare.rows.begin(), b = spare.other_rows.begin();
       a != spare.rows.end() && b != spare.other_rows.end();) {
    const auto order = compare_registers(list.register_row(*a), other.register_row(*b), spare.columns);
    if (order < 0) ++a;
    else if (order > 0) ++b;
    else {
      // The two trees share no variable, since a variable outside the bag is alive in only one child's subtree.
      u32 &root = list.roots[*a];
      const u32 other_root = other.roots[*b];
      if (root && other_root) root = append_entry(entries, {.first = root, .second = other_root});
      else if (other_root) root = other_root;
      list.cost_row(*a)[0] += other.cost_row(*b)[0];
      spare.list.append_row(list, *a);
      ++a, ++b;
    }
  }
  list.swap_rows(spare.list);
  list.optimal = list.optimal && other.optimal;
}

// Returns the registers in a tree of entries, indexed by TmpID. Every other temporary is in memory.
std::vector<RegisterID> registers_of(u32 root, std::span<const RegisterEntry> entries, const ConflictGraph &conflicts,
                                     std::size_t tmp_count) {
  std::vector<RegisterID> ret(tmp_count);
  for (std::vector<u32> work{root}; !work.empty();) {
    const u32 index = work.back();
    work.pop_back();
    if (!index) continue;
    const RegisterEntry &entry = entries[index];
    if (entry.id) ret[conflicts.tmps[entry.variable].value] = entry.id;
    work.push_back(entry.first);
    work.push_back(entry.second);
  }
  return ret;
}

} // namespace

RegisterAssignment assign_registers(const tac::Function &fn, const InstructionCFG &cfg, const ConflictGraph &conflicts,
                                    u8 register_count,
                                    const std::function<float(u32 vertex, std::span<const RegisterID> registers)> &cost,
                                    std::size_t max_assignments) {
  const TreeDecomposition tree =
      build_nice_tree_decomposition(build_tree_decomposition(cfg.graph, thorup_elimination_ordering(cfg.graph)));

  // A stack of lists, one for each visited subtree with an unvisited parent.
  std::vector<AssignmentList> lists;
  // Lists consumed by joins, whose memory later leaves reuse.
  std::vector<AssignmentList> free_lists;
  // Index 0 is unused.
  std::vector<RegisterEntry> entries(1);
  Spare spare{.next_positions = std::vector<std::size_t>(register_count + std::size_t{1}),
              .tmp_registers = std::vector<RegisterID>(fn.tmps.size())};
  // Walk the nodes backward, since every node precedes its children.
  for (const TreeDecomposition::Node &node : tree.nodes | std::views::reverse) {
    if (node.children.empty()) {
      if (free_lists.empty()) lists.emplace_back();
      else {
        lists.push_back(std::move(free_lists.back()));
        free_lists.pop_back();
      }
      make_leaf(lists.back());
    } else if (node.children.size() == 1) {
      const std::vector<u32> &child_bag = tree.nodes[node.children.front()].bag;
      const bool introduces = node.bag.size() > child_bag.size();
      const std::vector<u32> &larger = introduces ? node.bag : child_bag;
      const std::vector<u32> &smaller = introduces ? child_bag : node.bag;
      // The bags differ by one vertex.
      const auto at = std::ranges::mismatch(larger, smaller).in1;
      const auto position = static_cast<std::size_t>(at - larger.begin());
      if (introduces) introduce(lists.back(), *at, position, conflicts, register_count, cost, max_assignments, spare);
      else forget(lists.back(), position, node.bag, conflicts, entries, spare);
    } else {
      // build_nice_tree_decomposition numbers nodes depth first, so the last two lists belong to the two children.
      join(lists[lists.size() - 2], lists.back(), entries, spare);
      free_lists.push_back(std::move(lists.back()));
      lists.pop_back();
    }
  }

  // The root's bag is empty, so its list holds at most one row.
  AssignmentList &root = lists.back();
  if (root.size == 0) throw std::logic_error("assign_registers: the cost function rejects every assignment");
  return {.registers = registers_of(root.roots[0], entries, conflicts, fn.tmps.size()),
          .cost = root.cost_row(0)[0],
          .optimal = root.optimal};
}

} // namespace pepp::tc::regalloc
