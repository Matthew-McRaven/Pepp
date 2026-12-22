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

#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/verifier.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class PromoteCounter : u32 {
  SlotsPromoted = first_pass_counter,
  Count,
};

// Returns the name of a PromoteCounter, or an empty view for any other index.
std::string_view promote_counter_name(u32 index) noexcept;

// Turns each qualifying stack slot into a temporary, which the function may then define more than once. A slot
// qualifies if an alloc in the start block is its only definition, its only uses are as the address of a load or store,
// every access has the same size, every stored value has the same class, and no load extends a stored float. If some
// path loads a slot before storing to it, defines the temporary as undef in the start block. Returns an error for each
// qualifying slot with a load and no store, and leaves the function unchanged. Callers must pass a function passing
// verify(), with its names in the Module. If given a context, counts the promoted slots and, if it keeps remarks,
// records a missed remark for each slot that does not qualify.
std::vector<VerifierError> promote(Function &fn, const Module &module, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
