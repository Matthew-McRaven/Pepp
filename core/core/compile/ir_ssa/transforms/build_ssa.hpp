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

#include <expected>
#include <vector>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class BuildSSACounter : u32 {
  BlockParamsInserted = first_pass_counter,
  Count,
};

inline constexpr auto build_ssa_counter_names = pass_counter_names<BuildSSACounter>("block_params_inserted");

// Rewrites the function into SSA form, after QBE's ssa. If some path reads a temporary before any definition, returns
// an error for each such temporary and skips the rewrite.
std::vector<VerifierError> build_ssa(Function &fn, const Module &module, PassContext &context);
// Returns the number of inserted block parameters, so that the calling pass records it in its own counter.
std::expected<u64, std::vector<VerifierError>> build_ssa(Function &fn, const Module &module);

} // namespace pepp::tc::ssa
