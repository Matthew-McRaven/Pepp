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

#include <cstddef>
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Allocates registers, then places the function's label, code and slot equates. Returns the assignment, whose cost is
// the size of the prologue in bytes, plus each instruction's trial size times the LoopInfo::loop_weight() of its block.
// Limits register allocation as assign_registers() does. If the limit may have dropped a cheaper assignment, also places
// a comment before the function. Callers must pass a function in TAC form and a streamer on a context given to
// define_symbols().
// Throws std::runtime_error if the stack frame, with its return address and stack arguments, exceeds 0xFFFF bytes. Also
// throws as InstructionSelector, compute_frame_layout() and build_conflict_graph() do.
ralloc::RegisterAssignment lower_function(const ssa::Function &fn, const ssa::Module &module,
                                          Streamer<PepInstruction> &streamer,
                                          std::size_t max_assignments = ralloc::default_max_assignments);

} // namespace pepp::tc::backend::pep10
