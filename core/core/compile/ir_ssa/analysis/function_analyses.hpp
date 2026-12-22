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

#include <bitset>
#include <optional>
#include <string_view>
#include <utility>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/dominance_frontier.hpp"
#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"

namespace pepp::tc::ssa {

// An analysis of one function. A pass contract lists the analyses preserved by its pass.
enum class Analysis : u8 {
  ControlFlowGraph,
  DominatorTree,
  DominanceFrontier,
  LoopInfo,
  UseDefLists,
  Liveness,
  Count,
};

constexpr std::size_t analysis_count = std::to_underlying(Analysis::Count);

// Returns an empty view for Analysis::Count.
std::string_view analysis_name(Analysis analysis) noexcept;

// The analyses of one function, each present only if requested.
struct FunctionAnalyses {
  std::optional<ControlFlowGraph> cfg;
  std::optional<DominatorTree> dominators;
  std::optional<DominanceFrontier> frontiers;
  std::optional<LoopInfo> loops;
  std::optional<UseDefLists> use_def_lists;
  std::optional<Liveness> liveness;
};

FunctionAnalyses compute_analyses(const Function &fn, std::bitset<analysis_count> requested);

// Returns the analyses with unequal results in the two arguments, skipping any missing from either.
std::bitset<analysis_count> find_changed_analyses(const FunctionAnalyses &before, const FunctionAnalyses &after);

} // namespace pepp::tc::ssa
