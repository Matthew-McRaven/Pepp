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

#include <vector>
#include "core/compile/ir_tac/function.hpp"
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::backend::riscv {

// The places of a function's temporaries between blocks.
struct SpillPlacement {
  // Indexed by Block::id. The TmpIDs of the temporaries in registers at the end of the block.
  std::vector<bts::DynamicBitset> live_out;
  // Indexed by TmpID. The stack slot of a spilled temporary, otherwise null.
  std::vector<tac::Ref> stack_slots;
};

// Inserts stores and loads until the live values fit the registers, after QBE's spill. Callers must move each value
// whose place differs between two blocks. Throws std::runtime_error if the stack slots exceed max_spill_bytes.
SpillPlacement spill(tac::Function &fn);

} // namespace pepp::tc::backend::riscv
