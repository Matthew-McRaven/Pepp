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

#include <span>
#include <vector>
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/regalloc/instruction_cfg.hpp"
#include "core/ds/graph/undirected_graph.hpp"
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::regalloc {

// A variable is a temporary that the allocator may keep in a register. It fits in a register, some instruction or
// jump reads it, and it has no BaseOffsets entry, since selection recomputes a temporary with an entry at each use.
struct ConflictGraph {
  // Indexed by variable, in increasing order.
  std::vector<ssa::TmpID> tmps;
  // Indexed by InstructionCFG vertex. The variables alive after it, read or written by it, in increasing order.
  bts::VecGraph<u32> alive;
  // An edge joins two variables that cannot share a register.
  bts::UndirectedGraph graph;
};

// The graph's indices are positions in the list, and an edge joins two temporaries that cannot share storage. An
// operand that dies at an instruction does not conflict with that instruction's result. Callers must pass each
// temporary once, and a function in TAC form with its InstructionCFG and liveness.
bts::UndirectedGraph build_tmp_conflict_graph(const ssa::Function &fn, const InstructionCFG &cfg,
                                              const ssa::InstructionLiveness &liveness,
                                              std::span<const ssa::TmpID> tmps);

// Returns the positions of the temporaries each listed one is copied to or from, by decreasing total loop_weight().
std::vector<std::vector<u32>> find_copy_hints(const ssa::Function &fn, const ssa::LoopInfo &loops,
                                              std::span<const ssa::TmpID> tmps);

// Callers must pass a function in TAC form and its analyses. Throws std::logic_error if the vertices where any one
// variable is alive are not connected.
ConflictGraph build_conflict_graph(const ssa::Function &fn, const InstructionCFG &cfg,
                                   const ssa::InstructionLiveness &liveness, const ssa::BaseOffsets &base_offsets,
                                   const ssa::UseDefLists &use_defs, u32 register_size_in_bytes);

} // namespace pepp::tc::regalloc
