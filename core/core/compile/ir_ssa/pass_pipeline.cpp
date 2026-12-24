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

std::vector<Pass> codegen_prepare_passes(const DataLayout &target) {
  if (target.arch != Architecture::PEP10) return {};
  return {Pass::BuildTAC, Pass::SimplifyJumps, Pass::LowerSwitches, Pass::PlaceBlocks};
}

std::vector<Pass> optimization_passes(OptimizationLevel level) {
  if (level == OptimizationLevel::O0) return {Pass::BuildSSA};
  // inline runs first, so every later pass optimizes each inlined body along with its caller. sroa splits aggregates
  // into slots for promote. The first gvn gives equal addresses one temporary, so loadopt matches more loads.
  // tail_recursion_elimination needs the copies before a ret removed by the first gvn and gcm. loadopt needs the
  // dominance repaired by gcm.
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

} // namespace pepp::tc::ssa
