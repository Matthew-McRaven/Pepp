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
#include "core/compile/backend/function_lowering_info.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::pep10 {

struct FrameLayout {
  // Indexed by TmpID. The bytes from SP after the prologue to each temporary's memory, or nullopt for a temporary
  // without memory. For an Alloc, an aggregate call result or a byval parameter, that memory is the object whose
  // address the temporary holds.
  std::vector<std::optional<u32>> offsets;
  // The bytes that the prologue subtracts from SP.
  u32 size = 0;
};

// Gives memory to each Alloc, each aggregate call result with a temporary, and each used temporary without a register,
// a BaseOffsets entry or equivalent memory. Callers must pass a function that passes verify_out_of_ssa(), with analyses
// and an assignment built from its current state. Throws std::logic_error for an aggregate call result with more than
// one definition, and for an Alloc or such a result aligned above module.subtarget.layout.max_align.
FrameLayout compute_frame_layout(const FunctionLoweringInfo &info, const regalloc::RegisterAssignment &assignment);

// Returns the total size of a function's allocs, without padding. The frame gives each its own memory.
u64 sum_alloc_sizes(const tac::Function &fn, const tac::Module &module);

// Throws std::runtime_error for a stack frame over 0xFFFF bytes. Count the return address and the arguments too.
void check_stack_frame_size(u64 bytes);

} // namespace pepp::tc::backend::pep10
