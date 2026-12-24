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

namespace pepp::tc::ssa {

class PassContext;
struct Module;

enum class SimplifyCFGCounter : u32 {
  BlockParamsRemoved = first_pass_counter,
  BlocksMerged,
  JumpsReplaced,
  Count,
};

inline constexpr auto simplify_cfg_counter_names =
    pass_counter_names<SimplifyCFGCounter>("block_params_removed", "blocks_merged", "jumps_replaced");

// Replaces the parameters of each block with one incoming edge by copies of the edge's arguments, and appends the block
// to a predecessor ending in a `jump` to it. Replaces a `brif` or `switch` with one jump if its targets are one block
// with equal arguments, or empty blocks sharing a `jump`, `ret` or `trap`. Removes unreachable blocks, and repeats
// until no block merges and no jump changes.
void simplify_cfg(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::ssa
