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
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/regalloc/instruction_cfg.hpp"
#include "core/compile/regalloc/instruction_liveness.hpp"

namespace pepp::tc::backend {

// Groups temporaries of equal size that can share a stack slot, after LLVM's StackSlotColoring. Returns the slots by
// increasing size. Callers must pass each temporary once.
std::vector<std::vector<tac::TmpID>> color_slots(const tac::Function &fn, const regalloc::InstructionCFG &cfg,
                                                 const regalloc::InstructionLiveness &liveness,
                                                 const tac::LoopInfo &loops, std::span<const tac::TmpID> tmps);

} // namespace pepp::tc::backend
