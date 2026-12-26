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
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include <algorithm>
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/target/data_layout.hpp"

namespace pepp::tc::ssa {

std::vector<Pass> legalization_passes(const DataLayout &target) {
  switch (target.arch) {
  // Reduce strength first, since a shift or mask needs no call to compiler-rt.
  case Architecture::PEP8: [[fallthrough]];
  case Architecture::PEP9: [[fallthrough]];
  case Architecture::PEP10: return {Pass::StrengthReduction, Pass::ExpandLibcalls};
  default: return {};
  }
}

std::vector<Pass> ssa_repair_passes(IlForm form) {
  if (form == IlForm::SSADominanceBroken) return {Pass::GlobalCodeMotion};
  else if (form == IlForm::General) return {Pass::BuildSSA};
  return {};
}

std::vector<Pass> codegen_prepare_passes(OptimizationLevel level, const DataLayout &target) {
  if (target.arch != Architecture::PEP10) return {};
  std::vector<Pass> ret{Pass::BuildTAC, Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks};
  // Sink addresses after the last gvn, since gvn merges equal addresses.
  if (level != OptimizationLevel::O0) ret.insert(ret.begin(), Pass::SinkAddresses);
  return ret;
}

std::vector<Pass> optimization_passes(OptimizationLevel level) {
  if (level == OptimizationLevel::O0) return {Pass::BuildSSA};
  // inline runs first, so later passes optimize inlined bodies with their caller. sroa splits aggregates for promote.
  // The first gvn gives equal addresses one temporary, so loadopt matches more loads. loadopt needs the dominance
  // repaired by gcm. tail_recursion_elimination needs the first gvn and gcm to remove the copies before a ret.
  return {Pass::Inline,
          Pass::ScalarReplacementOfAggregates,
          Pass::Promote,
          Pass::BuildSSA,
          Pass::GlobalValueNumbering,
          Pass::GlobalCodeMotion,
          Pass::TailRecursionElimination,
          Pass::EliminateRedundantLoads,
          Pass::CoalesceStackSlots,
          Pass::GlobalValueNumbering,
          Pass::SimplifyCFG,
          Pass::GlobalCodeMotion};
}

std::vector<Pass> build_module_optimization_pipeline(OptimizationLevel level, std::optional<u32> pass_limit) {
  if (level == OptimizationLevel::O0) return {};
  std::vector<Pass> ret = optimization_passes(level);
  if (pass_limit) ret.resize(std::min<std::size_t>(*pass_limit, ret.size()));
  if (ret.empty()) return ret;
  // Append SSA repair passes, since the limit can end the list outside SSA form.
  const auto repair = ssa_repair_passes(check_pass_pipeline(ret).back());
  ret.insert(ret.end(), repair.begin(), repair.end());
  return ret;
}

std::vector<Pass> build_codegen_pipeline(OptimizationLevel level, const DataLayout &target,
                                         std::optional<u32> pass_limit) {
  std::vector<Pass> ret;
  // Without optimization passes, the front end's IL reaches legalization, which needs SSA form.
  if (build_module_optimization_pipeline(level, pass_limit).empty()) ret = ssa_repair_passes(IlForm::General);
  for (const auto &required : {legalization_passes(target), codegen_prepare_passes(level, target)})
    ret.insert(ret.end(), required.begin(), required.end());
  return ret;
}

std::vector<Pass> default_passes(OptimizationLevel level, const DataLayout &target, std::optional<u32> pass_limit) {
  std::vector<Pass> ret = build_module_optimization_pipeline(level, pass_limit);
  const auto codegen = build_codegen_pipeline(level, target, pass_limit);
  ret.insert(ret.end(), codegen.begin(), codegen.end());
  return ret;
}

} // namespace pepp::tc::ssa
