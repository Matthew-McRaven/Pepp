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
enum class InlineCounter : u32 {
  CallsInlined = first_pass_counter,
  Count,
};

inline constexpr auto inline_counter_names = pass_counter_names<InlineCounter>("calls_inlined");

// Replaces calls with copies of the callee's body, after LLVM's inliner. Inlines an internal function used by one call
// at any size, and other callees up to a cost threshold. Removes an internal function after replacing all its uses.
// Keeps calls of recursive, variadic and common functions and of functions with a non-static alloc, and calls with a
// mismatched signature or an aggregate too large for one blit.
void inline_functions(Module &module, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
