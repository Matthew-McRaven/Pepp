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
#include "core/compile/ir_tac/analysis/liveness.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/ds/ragged_array.hpp"
#include "core/integers.h"

namespace pepp::tc::regalloc {

// The temporaries live after each instruction and terminator. A temporary dies at an instruction or terminator that
// reads or writes it, if live_after() omits it. For example, at `%b = copy %a`, %a dies if nothing reads its value
// afterwards, and %b dies at once if nothing reads its value. Any change to the function invalidates the liveness.
class InstructionLiveness {
public:
  InstructionLiveness(const tac::Function &fn, const tac::Liveness &liveness);
  // Returns temporaries in increasing TmpID order. After a terminator, they are those of Liveness::live_out(), which
  // include the terminator's arguments.
  std::span<const tac::TmpID> live_after(tac::ProgramPoint point) const;
  // Returns the temporaries of Liveness::live_in(), in increasing TmpID order.
  std::span<const tac::TmpID> live_in(const tac::Block &block) const;

private:
  // Indexed by Block::id. The position of the block's first instruction or terminator, counting instructions and
  // terminators in layout order.
  std::vector<u32> _first_positions;
  // Indexed by position.
  bts::RaggedArray<tac::TmpID> _live_after;
  // Indexed by Block::id.
  bts::RaggedArray<tac::TmpID> _live_in;
};

} // namespace pepp::tc::regalloc
