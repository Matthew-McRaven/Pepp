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
#include "core/compile/ir_tac/block.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/ds/ragged_array.hpp"
#include "core/integers.h"

namespace pepp::tc::regalloc {

// A control flow graph with one vertex per instruction and terminator, in layout order. Any change to the function
// invalidates the graph.
struct InstructionCFG {
  // Indexed by vertex. The instruction or terminator at the vertex.
  std::vector<tac::ProgramPoint> points;
  // The successors of each vertex.
  bts::RaggedArray<u32> graph;
};

// Keeps duplicate edges. Throws std::logic_error if a successor is outside the function.
InstructionCFG build_instruction_cfg(const tac::Function &fn);

} // namespace pepp::tc::regalloc
