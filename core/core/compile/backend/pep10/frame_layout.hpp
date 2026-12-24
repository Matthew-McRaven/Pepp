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
#include "core/compile/backend/pep10/function_lowering_info.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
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

// Gives memory to each Alloc, each aggregate call result with a temporary, and each used temporary with neither a
// register nor a BaseOffsets entry. For a parameter passed on the stack, the offset locates its argument. Temporaries
// of different sizes never share a slot. Callers must pass a function that passes verify_tac(), with analyses and an
// assignment built from its current state. Throws std::logic_error for an aggregate call result with more than one
// definition, and for an Alloc or such a result aligned above module.layout.max_align.
FrameLayout compute_frame_layout(const FunctionLoweringInfo &info, const ralloc::RegisterAssignment &assignment);

} // namespace pepp::tc::backend::pep10
