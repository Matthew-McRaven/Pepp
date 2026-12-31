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

#include "core/compile/regalloc/conflict_graph.hpp"
#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include "core/compile/ir_tac/traversal.hpp"
#include "core/ds/disjoint_set.hpp"
#include "core/ds/sorted_vector.hpp"

namespace pepp::tc::regalloc {

namespace {
// Returns the temporaries that have a variable, in increasing order.
std::vector<tac::TmpID> find_variables(const tac::Function &fn, const tac::BaseOffsets &base_offsets,
                                       const tac::UseDefLists &use_defs, u32 register_size_in_bytes) {
  std::vector<tac::TmpID> ret;
  for (u32 tmp = 1; tmp < fn.tmps.size(); ++tmp) {
    const tac::TmpID id{tmp};
    if (!use_defs.uses(id).empty() && tac::size_of(fn.tmps[tmp].cls) <= register_size_in_bytes &&
        !base_offsets.find(id))
      ret.push_back(id);
  }
  return ret;
}

// Returns each listed temporary's position, indexed by TmpID. Unlisted temporaries hold nullopt.
std::vector<std::optional<u32>> tmp_positions(const tac::Function &fn, std::span<const tac::TmpID> tmps) {
  std::vector<std::optional<u32>> ret(fn.tmps.size());
  for (u32 position = 0; position < tmps.size(); ++position) ret[tmps[position].value] = position;
  return ret;
}

void check_connected(const InstructionCFG &cfg, const bts::VecGraph<u32> &alive, std::size_t variable_count) {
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

  bts::DisjointSet sets(entry_count);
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

bts::UndirectedGraph build_tmp_conflict_graph(const tac::Function &fn, const InstructionCFG &cfg,
                                              const InstructionLiveness &liveness, std::span<const tac::TmpID> tmps) {
  const std::vector<std::optional<u32>> positions = tmp_positions(fn, tmps);
  bts::UndirectedGraph ret(tmps.size());
  // Adds an edge between a temporary receiving a value and each temporary in a list.
  const auto add_edges = [&](tac::TmpID written, std::span<const tac::TmpID> others) {
    const std::optional<u32> position = positions[written.value];
    if (!position) return;
    for (const tac::TmpID other : others)
      if (const std::optional<u32> to = positions[other.value]) ret.add_edge(*position, *to);
  };

  // Of two temporaries live at one point, one is live where the other is written, so only writes need edges.
  for (const tac::Block *block : fn.blocks) {
    for (const tac::TmpID param : block->params) {
      add_edges(param, block->params);
      add_edges(param, liveness.live_in(*block));
    }
  }
  // Undefined values are never written, but live from the start of the function.
  const std::span<const tac::TmpID> live_at_entry = liveness.live_in(*fn.entry());
  for (const tac::TmpID tmp : live_at_entry) add_edges(tmp, live_at_entry);
  // An unread result still overwrites its storage, so give every result its edges.
  for (const tac::ProgramPoint point : cfg.points)
    if (const tac::Ins *ins = point.ins(); ins && ins->to.is_tmp())
      add_edges(ins->to.tmp_id(), liveness.live_after(point));
  return ret;
}

std::vector<std::vector<u32>> find_copy_hints(const tac::Function &fn, const tac::LoopInfo &loops,
                                              std::span<const tac::TmpID> tmps) {
  const std::vector<std::optional<u32>> positions = tmp_positions(fn, tmps);
  // Indexed by position. Maps the position of each temporary at the other end of a copy to the weight of those copies.
  std::vector<std::map<u32, float>> weights(tmps.size());
  for (const tac::Block *block : fn.blocks) {
    const auto weight = static_cast<float>(loops.loop_weight(block));
    const auto add_copy = [&](tac::Ref result, tac::Ref operand) {
      if (!result.is_tmp() || !operand.is_tmp()) return;
      const std::optional<u32> from = positions[operand.index], to = positions[result.index];
      if (!from || !to || from == to) return;
      weights[*from][*to] += weight;
      weights[*to][*from] += weight;
    };
    for (const tac::Ins &ins : block->ins)
      if (ins.op.opcode == tac::Opcode::Copy) add_copy(ins.to, ins.args[0]);
    for (const auto &[successor, args] : block->terminator.successors)
      for (std::size_t i = 0; i < args.size(); ++i) add_copy(tac::Ref::tmp(successor->params[i]), args[i]);
  }

  std::vector<std::vector<u32>> ret(tmps.size());
  for (std::size_t i = 0; i < ret.size(); ++i) {
    std::ranges::copy(weights[i] | std::views::keys, std::back_inserter(ret[i]));
    std::ranges::stable_sort(ret[i], std::ranges::greater{}, [&](u32 other) { return weights[i].at(other); });
  }
  return ret;
}

ConflictGraph build_conflict_graph(const tac::Function &fn, const InstructionCFG &cfg,
                                   const InstructionLiveness &liveness, const tac::BaseOffsets &base_offsets,
                                   const tac::UseDefLists &use_defs, u32 register_size_in_bytes) {
  std::vector<tac::TmpID> tmps = find_variables(fn, base_offsets, use_defs, register_size_in_bytes);
  const std::vector<std::optional<u32>> variable_of = tmp_positions(fn, tmps);
  bts::UndirectedGraph graph = build_tmp_conflict_graph(fn, cfg, liveness, tmps);

  // The variables of the current vertex.
  std::vector<u32> point_variables;
  const auto add_variable = [&](tac::TmpID tmp) {
    if (const std::optional<u32> variable = variable_of[tmp.value]) point_variables.push_back(*variable);
  };
  const auto add_ref = [&](tac::Ref ref) {
    if (ref.is_tmp()) add_variable(ref.tmp_id());
  };

  // (vertex, variable) pairs.
  std::vector<std::pair<u32, u32>> alive;
  for (u32 vertex = 0; vertex < cfg.points.size(); ++vertex) {
    const tac::ProgramPoint point = cfg.points[vertex];
    const tac::Ins *ins = point.ins();
    point_variables.clear();
    std::ranges::for_each(liveness.live_after(point), add_variable);
    if (ins) {
      add_ref(ins->to);
      tac::for_each_operand(fn, *ins, add_ref);
    } else {
      tac::for_each_operand(point.block->terminator, add_ref);
    }
    bts::sort_unique(point_variables);
    for (const u32 variable : point_variables) alive.emplace_back(vertex, variable);
  }

  ConflictGraph ret{std::move(tmps), bts::VecGraph<u32>(cfg.points.size(), alive), std::move(graph)};
  check_connected(cfg, ret.alive, ret.tmps.size());
  return ret;
}

} // namespace pepp::tc::regalloc
