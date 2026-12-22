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
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class BuildSSACounter : u32 {
  BlockParamsInserted = first_pass_counter,
  UndefOperands,
  Count,
};

// Returns the name of a BuildSSACounter, or an empty view for any other index.
std::string_view build_ssa_counter_name(u32 index) noexcept;

// Rewrites the function into SSA form, merging definitions with block parameters. Removes unreachable blocks first.
// Callers must pass a function passing verify(). A read reached by no definition becomes undef. Such a read keeps its
// temporary instead if every definition is dead at the end of its block, or if the only definition is in the start
// block or in a block containing every use. Throws std::logic_error if the jump of a reachable block targets one
// outside the function. If given a context, counts the block parameters inserted and the operands and block arguments
// set to undef.
void build_ssa(Function &fn, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
