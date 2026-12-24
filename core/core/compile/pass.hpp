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

#include <optional>
#include <string_view>

namespace pepp::tc {

enum class Pass {
  // The log marker for run 0.
  Input,
  AliasAnalysis,
  BuildSSA,
  BuildTAC,
  CoalesceStackSlots,
  ConstantFolding,
  CopyPropagation,
  DeadArgumentElimination,
  DeadCodeElimination,
  DeadStoreElimination,
  EliminateRedundantLoads,
  ExpandLibcalls,
  ExpandWideIntegers,
  FunctionMemoryEffects,
  GlobalCodeMotion,
  GlobalValueNumbering,
  IdenticalCodeFolding,
  InductionVariableSimplification,
  Inline,
  InternalCallingConvention,
  JumpThreading,
  LoopMemoryPromotion,
  LoopRotation,
  LoopStrengthReduction,
  LowerSwitches,
  MarkColdBlocks,
  NamedReturnValueOptimization,
  NarrowWidthPropagation,
  OutlineColdPaths,
  Peephole,
  PlaceBlocks,
  PlaceColdBlocks,
  Promote,
  RemoveUnreachableBlocks,
  ScalarReplacementOfAggregates,
  SimplifyCFG,
  SimplifyForTarget,
  SimplifyJumps,
  StrengthReduction,
  TailMerge,
  TailRecursionElimination,
  WrapConstantCalls,
  // A predecessor that no pipeline can satisfy.
  Impossible,
  Count,
};

std::string_view pass_name(Pass pass) noexcept;
std::optional<Pass> find_pass(std::string_view name) noexcept;

} // namespace pepp::tc
