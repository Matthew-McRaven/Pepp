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

#include <optional>
#include <vector>
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ralloc/instruction_cfg.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::pep10 {

// The stack memory of a function.
struct FrameLayout {
  // Indexed by TmpID. The bytes from the stack pointer to each temporary's memory once the prologue has run, or nullopt
  // for a temporary without memory. An Alloc's result, an aggregate call result and a byval parameter each hold an
  // address, and the offset locates the object at that address.
  std::vector<std::optional<u32>> offsets;
  // How many bytes the prologue subtracts from the stack pointer.
  u32 size = 0;
};

// Places in the frame each Alloc, each aggregate call result that has a temporary, and each used temporary with neither
// a register nor a BaseOffsets entry. If a parameter's argument is on the stack, the parameter's offset locates that
// argument instead. Temporaries of one size may share a slot unless build_tmp_conflict_graph() finds a conflict between
// them. Temporaries of different sizes never share, since selection may store one word of a result before it reads the
// next word of an operand. Callers must pass a function in TAC form, with analyses and an assignment built from its
// current state. Throws std::logic_error for an Alloc outside the start block or without a non-negative constant size,
// and for an aggregate call result with more than one definition. Also throws it if an Alloc or an aggregate call
// result is aligned above module.layout.max_align.
FrameLayout compute_frame_layout(const ssa::Function &fn, const ssa::Module &module, const ssa::UseDefLists &use_defs,
                                 const ssa::BaseOffsets &base_offsets, const ralloc::InstructionCFG &cfg,
                                 const ssa::InstructionLiveness &liveness,
                                 const ralloc::RegisterAssignment &assignment);

} // namespace pepp::tc::backend::pep10
