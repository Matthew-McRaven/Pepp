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

#include "core/compile/ralloc/conflict_graph.hpp"
#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/ds/disjoint_set.hpp"

namespace pepp::tc::ralloc {

namespace {
// Returns the temporaries that have a variable, in increasing order.
std::vector<ssa::TmpID> find_variables(const ssa::Function &fn, const ssa::BaseOffsets &base_offsets) {
  const ssa::UseDefLists use_defs(fn);
  std::vector<ssa::TmpID> ret;
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const ssa::TmpID id{tmp};
    // The A and X registers hold 2 bytes each, so wider temporaries stay in memory.
    if (!use_defs.uses(id).empty() && ssa::size_of(fn.tmps[tmp].cls) <= 2 && !base_offsets.find(id)) ret.push_back(id);
  }
  return ret;
}

// Returns each listed temporary's position, indexed by TmpID. Unlisted temporaries hold nullopt.
std::vector<std::optional<u32>> tmp_positions(const ssa::Function &fn, std::span<const ssa::TmpID> tmps) {
  std::vector<std::optional<u32>> ret(fn.tmps.size());
  for (u32 position = 0; position < tmps.size(); ++position) ret[tmps[position].value] = position;
  return ret;
}

void sort_unique(std::vector<u32> &variables) {
  std::ranges::sort(variables);
  variables.erase(std::ranges::unique(variables).begin(), variables.end());
}

// Adds an edge between every two of the variables.
void add_clique(UndirectedGraph &graph, std::span<const u32> variables) {
  for (std::size_t i = 0; i < variables.size(); ++i)
    for (const u32 other : variables.subspan(i + 1)) graph.add_edge(variables[i], other);
}

void check_connected(const InstructionCFG &cfg, const VecGraph<u32> &alive, std::size_t variable_count) {
  // Indexed by vertex. The position of its first variable, counting the variables of all vertices in order.
  std::vector<u32> first_entries(cfg.graph.size());
  // Indexed by variable. The number of disjoint sets holding its entries.
  std::vector<u32> set_counts(variable_count);
  u32 entry_count = 0;
  for (u32 vertex = 0; vertex < cfg.graph.size(); ++vertex) {
    first_entries[vertex] = entry_count;
    const std::span<const u32> row = alive.successors(vertex);
    entry_count += static_cast<u32>(row.size());
    for (const u32 variable : row) ++set_counts[variable];
  }

  DisjointSet sets(entry_count);
  for (u32 from = 0; from < cfg.graph.size(); ++from) {
    const std::span<const u32> from_row = alive.successors(from);
    for (const u32 to : cfg.graph.successors(from)) {
      const std::span<const u32> to_row = alive.successors(to);
      // The rows are sorted, so one merge pass finds the variables alive at both ends of the edge.
      for (u32 i = 0, j = 0; i < from_row.size() && j < to_row.size();) {
        if (from_row[i] < to_row[j]) ++i;
        else if (to_row[j] < from_row[i]) ++j;
        else {
          if (sets.unite(first_entries[from] + i, first_entries[to] + j)) --set_counts[from_row[i]];
          ++i, ++j;
        }
      }
    }
  }
  if (std::ranges::any_of(set_counts, [](u32 count) { return count > 1; }))
    throw std::logic_error("build_conflict_graph: the vertices where a variable is alive are not connected");
}
} // namespace

UndirectedGraph build_tmp_conflict_graph(const ssa::Function &fn, const InstructionCFG &cfg,
                                         const ssa::InstructionLiveness &liveness, std::span<const ssa::TmpID> tmps) {
  const std::vector<std::optional<u32>> positions = tmp_positions(fn, tmps);
  // The listed temporaries holding a value at the current vertex, or on entry.
  std::vector<u32> clique;
  const auto add_tmp = [&](ssa::TmpID tmp) {
    if (const std::optional<u32> position = positions[tmp.value]) clique.push_back(*position);
  };

  UndirectedGraph ret(tmps.size());
  // Every parameter holds a value on entry without an instruction writing it, so add their edges before the walk.
  if (const ssa::Block *start = fn.start()) std::ranges::for_each(start->params, add_tmp);
  add_clique(ret, clique);

  for (const ssa::ProgramPoint point : cfg.points) {
    clique.clear();
    std::ranges::for_each(liveness.live_after(point), add_tmp);
    // Add the result even if nothing reads it, since writing it still overwrites its storage.
    if (point.index < point.block->ins.size()) {
      const ssa::Ref to = point.block->ins[point.index].to;
      if (to.is_tmp()) add_tmp(to.tmp_id());
    }
    add_clique(ret, clique);
  }
  return ret;
}

std::vector<std::vector<u32>> find_copy_hints(const ssa::Function &fn, const ssa::LoopInfo &loops,
                                              std::span<const ssa::TmpID> tmps) {
  const std::vector<std::optional<u32>> positions = tmp_positions(fn, tmps);
  // Indexed by position. Maps the position of each temporary at the other end of a copy to the weight of those copies.
  std::vector<std::map<u32, float>> weights(tmps.size());
  for (const ssa::Block *block : fn.blocks)
    for (const ssa::Ins &ins : block->ins) {
      if (ins.op.op != ssa::Op::Copy || !ins.args[0].is_tmp()) continue;
      const std::optional<u32> from = positions[ins.args[0].tmp_id().value], to = positions[ins.to.tmp_id().value];
      if (!from || !to) continue;
      const auto weight = static_cast<float>(loops.loop_weight(block));
      weights[*from][*to] += weight;
      weights[*to][*from] += weight;
    }

  std::vector<std::vector<u32>> ret(tmps.size());
  for (std::size_t i = 0; i < ret.size(); ++i) {
    std::ranges::copy(weights[i] | std::views::keys, std::back_inserter(ret[i]));
    std::ranges::stable_sort(ret[i], std::ranges::greater{}, [&](u32 other) { return weights[i].at(other); });
  }
  return ret;
}

ConflictGraph build_conflict_graph(const ssa::Function &fn, const InstructionCFG &cfg,
                                   const ssa::InstructionLiveness &liveness, const ssa::BaseOffsets &base_offsets) {
  std::vector<ssa::TmpID> tmps = find_variables(fn, base_offsets);
  const std::vector<std::optional<u32>> variable_of = tmp_positions(fn, tmps);
  UndirectedGraph graph = build_tmp_conflict_graph(fn, cfg, liveness, tmps);

  // The variables of the current vertex.
  std::vector<u32> point_variables;
  const auto add_variable = [&](ssa::TmpID tmp) {
    if (const std::optional<u32> variable = variable_of[tmp.value]) point_variables.push_back(*variable);
  };
  const auto add_ref = [&](ssa::Ref ref) {
    if (ref.is_tmp()) add_variable(ref.tmp_id());
  };

  // (vertex, variable) pairs.
  std::vector<std::pair<u32, u32>> alive;
  for (u32 vertex = 0; vertex < cfg.points.size(); ++vertex) {
    const ssa::ProgramPoint point = cfg.points[vertex];
    const ssa::Ins *ins = point.index < point.block->ins.size() ? &point.block->ins[point.index] : nullptr;
    point_variables.clear();
    std::ranges::for_each(liveness.live_after(point), add_variable);
    if (ins) {
      add_ref(ins->to);
      ssa::for_each_operand(fn, *ins, add_ref);
    } else {
      ssa::for_each_operand(point.block->jump, add_ref);
    }
    sort_unique(point_variables);
    for (const u32 variable : point_variables) alive.emplace_back(vertex, variable);
  }

  ConflictGraph ret{std::move(tmps), VecGraph<u32>(cfg.points.size(), alive), std::move(graph)};
  check_connected(cfg, ret.alive, ret.tmps.size());
  return ret;
}

} // namespace pepp::tc::ralloc
