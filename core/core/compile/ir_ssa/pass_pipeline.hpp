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
#include <span>
#include <vector>
#include "core/compile/ir_ssa/il_form.hpp"
#include "core/compile/pass.hpp"
#include "core/integers.h"
#include "core/math/geom/interval_set.hpp"

namespace pepp::tc {
struct DataLayout;
}

namespace pepp::tc::ssa {

enum class OptimizationLevel : u8 { O0, O1, O2 };

// A selection of passes, by position and by name.
struct OptBisect {
  // The 1-based numbers of the optimization passes to run. If unset, run them all.
  std::optional<core::IntervalSet<u32>> intervals;
  std::vector<Pass> disabled;

  // Returns true if the pass is selected. Positions in a pass list start at 1.
  bool should_run_pass(Pass pass, u32 number) const;
  // Numbers the list from 1, and returns the passes accepted by should_run_pass().
  std::vector<Pass> limit_passes(std::span<const Pass> passes) const;
};

// Returns the passes of an optimization level. The first pass accepts the general IL produced by the C front end.
std::vector<Pass> optimization_passes(OptimizationLevel level);
// Returns the passes rewriting each operation unsupported by the target's backend.
std::vector<Pass> legalization_passes(const DataLayout &target);
// Returns the passes which restore SSA form. Returns none for IL already in SSA form or in TAC.
std::vector<Pass> ssa_repair_passes(IlForm form);
// Returns the passes preparing legalized IL for the target's instruction selector, after LLVM's CodeGenPrepare.
std::vector<Pass> codegen_prepare_passes(OptimizationLevel level, const DataLayout &target);
// Returns the selected optimization passes, followed by the passes restoring SSA form. At -O0, returns none.
std::vector<Pass> build_module_optimization_pipeline(OptimizationLevel level, const OptBisect &opt_bisect);
// Returns the enabled legalization and codegen preparation passes. If no optimization pass runs, `BuildSSA` is first.
std::vector<Pass> build_codegen_pipeline(OptimizationLevel level, const DataLayout &target,
                                         const OptBisect &opt_bisect);
// Returns the passes of build_module_optimization_pipeline, followed by those of build_codegen_pipeline.
std::vector<Pass> default_passes(OptimizationLevel level, const DataLayout &target, const OptBisect &opt_bisect = {});

} // namespace pepp::tc::ssa
