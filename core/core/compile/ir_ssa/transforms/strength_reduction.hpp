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

#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

class PassContext;
struct Module;

enum class StrengthReductionCounter : u32 {
  StrengthReductions = first_pass_counter,
  Count,
};

inline constexpr auto strength_reduction_counter_names =
    pass_counter_names<StrengthReductionCounter>("strength_reductions");

// Rewrites integer mul by a constant as shifts, adds and subs, after GCC's synth_mult, and div and rem by powers of two
// as cheaper instructions, after LLVM's InstCombine and DAGCombiner. Keeps a mul which needs more adds and subs than
// the target allows, or whose constant is negative and near zero (e.g., -3). Computes any other rem from an earlier
// quotient in its block, after LLVM's DivRemPairs, if the mul by the divisor becomes shifts.
void strength_reduction(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::ssa
