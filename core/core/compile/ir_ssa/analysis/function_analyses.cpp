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
#include "core/compile/ir_ssa/analysis/function_analyses.hpp"
#include <array>

namespace pepp::tc::ssa {
namespace {

constexpr std::array<std::string_view, analysis_count> analysis_names{
    "control flow graph", "dominator tree", "dominance frontiers", "loops", "use-def lists", "liveness",
};

constexpr std::size_t bit(Analysis analysis) { return std::to_underlying(analysis); }

// A result missing from either side is not a difference.
template <typename Result> bool differs(const std::optional<Result> &before, const std::optional<Result> &after) {
  return before && after && *before != *after;
}

} // namespace

std::string_view analysis_name(Analysis analysis) noexcept {
  const auto index = bit(analysis);
  return index < analysis_names.size() ? analysis_names[index] : std::string_view{};
}

FunctionAnalyses compute_analyses(const Function &fn, std::bitset<analysis_count> requested) {
  const auto requests_analysis = [&](Analysis analysis) { return requested.test(bit(analysis)); };
  FunctionAnalyses result;
  if (requests_analysis(Analysis::UseDefLists)) result.use_def_lists.emplace(fn);
  // Every analysis except the use-def lists reads the graph.
  auto from_cfg = requested;
  from_cfg.reset(bit(Analysis::UseDefLists));
  if (from_cfg.none()) return result;

  ControlFlowGraph cfg(fn);
  const bool requests_tree =
      requests_analysis(Analysis::DominatorTree) || requests_analysis(Analysis::DominanceFrontier);
  std::optional<DominatorTree> tree;
  if (requests_tree) tree.emplace(fn, cfg);
  if (requests_analysis(Analysis::DominanceFrontier)) result.frontiers.emplace(fn, cfg, *tree);
  if (requests_analysis(Analysis::LoopInfo)) result.loops.emplace(fn, cfg);
  if (requests_analysis(Analysis::Liveness)) result.liveness.emplace(fn, cfg);
  // No result points into the graph or the tree, so move both into the result.
  if (requests_analysis(Analysis::DominatorTree)) result.dominators = std::move(tree);
  if (requests_analysis(Analysis::ControlFlowGraph)) result.cfg = std::move(cfg);
  return result;
}

std::bitset<analysis_count> find_changed_analyses(const FunctionAnalyses &before, const FunctionAnalyses &after) {
  std::bitset<analysis_count> changed;
  changed.set(bit(Analysis::ControlFlowGraph), differs(before.cfg, after.cfg));
  changed.set(bit(Analysis::DominatorTree), differs(before.dominators, after.dominators));
  changed.set(bit(Analysis::DominanceFrontier), differs(before.frontiers, after.frontiers));
  changed.set(bit(Analysis::LoopInfo), differs(before.loops, after.loops));
  changed.set(bit(Analysis::UseDefLists), differs(before.use_def_lists, after.use_def_lists));
  changed.set(bit(Analysis::Liveness), differs(before.liveness, after.liveness));
  return changed;
}

} // namespace pepp::tc::ssa
