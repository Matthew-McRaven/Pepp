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
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class TailRecursionCounter : u32 {
  TailCallsEliminated = first_pass_counter,
  Count,
};

inline constexpr auto tail_recursion_counter_names = pass_counter_names<TailRecursionCounter>("tail_calls_eliminated");

// Replaces each self-recursive tail call by a jump to a new loop header, after LLVM's TailRecursionElimination. Keeps
// every call of a function which is variadic, has common linkage, takes a byval parameter, returns an aggregate, has a
// non-static alloc or lets the address of a local escape.
void eliminate_tail_recursion(Function &fn, const c::DataLayout &layout, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
