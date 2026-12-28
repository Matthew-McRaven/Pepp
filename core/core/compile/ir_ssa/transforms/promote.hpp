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

#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class PromoteCounter : u32 {
  SlotsPromoted = first_pass_counter,
  BlockParamsInserted,
  Count,
};

inline constexpr auto promote_counter_names =
    pass_counter_names<PromoteCounter>("slots_promoted", "block_params_inserted");

// Turns each qualifying stack slot into temporaries, after QBE's promote and LLVM's mem2reg. A load reads undef on a
// path with no earlier store. If any slot qualifies, rewrites the function into SSA form and returns the errors of
// build_ssa().
std::vector<VerifierError> promote(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::ssa
