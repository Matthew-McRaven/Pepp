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
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

class PassContext;

// A caller's count includes the count of each callee inlined into it.
enum class InlineFunctionsCounter : u32 {
  CallsInlined = first_pass_counter,
  Count,
};

inline constexpr auto inline_functions_counter_names = pass_counter_names<InlineFunctionsCounter>("calls_inlined");

// Inlines calls, after LLVM's inliner. Inlines an internal function used by one call at any size, and other callees up
// to a cost threshold. Removes each internal function once it inlines every use.
void inline_functions(Module &module, PassContext &context);

} // namespace pepp::tc::ssa
