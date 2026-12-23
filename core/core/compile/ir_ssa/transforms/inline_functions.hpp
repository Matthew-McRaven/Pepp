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

// Credit each inlined call to the function holding its body after all inlining.
enum class InlineCounter : u32 {
  CallsInlined = first_pass_counter,
  Count,
};

inline constexpr auto inline_counter_names = pass_counter_names<InlineCounter>("calls_inlined");

// Replaces the only direct call of each internal function by a copy of its body, after LLVM's InlineFunction, and
// removes the function. Keeps recursive, variadic and address-taken functions, and functions with a non-static alloc.
// Also keeps a callee whose only call disagrees with its signature, or which passes or returns an aggregate too large
// for one blit.
void inline_functions(Module &module, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
