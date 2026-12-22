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
#include "core/compile/ir_ssa/block.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ralloc {

// The control flow graph of a function with one vertex per instruction and jump, since register allocation places
// values at each one. Vertices follow layout order. Adding or removing a block, or changing instructions or a jump,
// invalidates the graph.
struct InstructionCFG {
  // Indexed by vertex. The instruction or jump at the vertex.
  std::vector<ssa::InsSite> sites;
  // The successors of each vertex.
  VecGraph<u32> graph;
};

// Builds the graph, with an edge from each instruction to the next vertex and from each jump to the first vertex of
// each target, keeping duplicates. Throws std::logic_error if a jump targets a block outside the function.
InstructionCFG build_instruction_cfg(const ssa::Function &fn);

} // namespace pepp::tc::ralloc
