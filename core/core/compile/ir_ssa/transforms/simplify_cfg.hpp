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

enum class SimplifyCFGCounter : u32 {
  BlockParamsRemoved = first_pass_counter,
  BlocksMerged,
  JumpsReplaced,
  Count,
};

// Returns the name of a SimplifyCFGCounter, or an empty view for any other index.
std::string_view simplify_cfg_counter_name(u32 index) noexcept;

// In each block with one incoming edge, replaces the parameters with copies of the edge's arguments. If that edge is a
// `jump`, appends the block to its predecessor. Replaces a `brif` or `switch` with a `jump` if its targets are all one
// block with equal arguments. If instead every target is an empty block (no parameters, only nops) with the same
// `jump`, `ret` or `trap`, replaces the `brif` or `switch` with that jump. Removes unreachable blocks, and repeats
// until no block merges and no jump changes. Preserves SSA form. The function must pass verify(). If given a context,
// counts the removed parameters, merged blocks and replaced jumps.
void simplify_cfg(Function &fn, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
