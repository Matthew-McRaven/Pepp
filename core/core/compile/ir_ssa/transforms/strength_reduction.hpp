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

// Rewrites each integer multiplication, unsigned division and unsigned remainder by a power of two as a left shift,
// right shift or mask, as LLVM's InstCombine does. Expands each signed division and remainder by a positive power of
// two into at most five instructions, as LLVM's DAGCombiner does.
void strength_reduction(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::ssa
