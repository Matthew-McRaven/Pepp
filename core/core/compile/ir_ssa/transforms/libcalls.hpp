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
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class LibcallCounter : u32 {
  StrengthReductions = first_pass_counter,
  Count,
};

// Returns the name of a LibcallCounter, or an empty view for any other index.
std::string_view libcall_counter_name(u32 index) noexcept;

// The compiler includes implementations for integer multiplication, division, remainder, non-constant shifts, etc.
// On platforms missing these instructions, the compiler will replace an SSA instruction with a call to these functions.
// Function names are modeled after GCC's runtime methods. If given a context, counts the instructions rewritten as
// shifts or masks instead of calls.
void expand_libcalls(Module &module, PassContext *context = nullptr);
// Returns true if the symbol is a compiler-rt function called by expand_libcalls() (e.g., __mulhi3).
bool is_libcall(std::string_view symbol);

} // namespace pepp::tc::ssa
