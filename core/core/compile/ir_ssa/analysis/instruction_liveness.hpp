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
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// Register allocation and instruction selection must know which values are still needed after each instruction, since
// those values take up registers. Liveness gives them only at the head and end of each block. This class gives them
// after every instruction and jump. A temporary is live at a point if some path from there reads it before writing it.
//
// A temporary dies at an instruction or jump that reads or writes it, if live_after() omits it. For example, at
// `%b = copy %a`, %a dies if nothing reads its value afterwards, and %b dies at once if nothing reads its value. Adding
// or removing a block, or changing instructions, parameters or a jump, invalidates the liveness.
class InstructionLiveness {
public:
  // Callers must build the liveness from the function's current state.
  InstructionLiveness(const Function &fn, const Liveness &liveness);
  // Returns the temporaries live after the instruction or jump, in increasing TmpID order. After a jump, they are the
  // temporaries of Liveness::live_out(), which include the arguments of the jump.
  std::span<const TmpID> live_after(InsSite site) const;

private:
  // Indexed by Block::id. The position of each block's first instruction or jump. Positions count the instructions and
  // jumps of the function in layout order.
  std::vector<u32> _first_positions;
  // Indexed by position.
  VecGraph<TmpID> _live_after;
};

} // namespace pepp::tc::ssa
