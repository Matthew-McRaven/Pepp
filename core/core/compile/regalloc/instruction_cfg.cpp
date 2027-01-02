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

#include "core/compile/regalloc/instruction_cfg.hpp"
#include <utility>
#include "core/compile/ir_tac/analysis/cfg.hpp"

namespace pepp::tc::regalloc {

InstructionCFG build_instruction_cfg(const tac::Function &fn) {
  std::vector<tac::ProgramPoint> points;
  // Indexed by Block::id. A successor may be a later block, so record each first vertex before adding edges.
  std::vector<u32> first_vertices(fn.blocks.size());
  for (const tac::Block *block : fn.blocks) {
    first_vertices[block->id] = static_cast<u32>(points.size());
    for (u32 index = 0; index <= block->ins.size(); ++index) points.push_back({block, index});
  }

  std::vector<std::pair<u32, u32>> edges;
  for (const tac::Block *block : fn.blocks) {
    const u32 terminator_vertex = first_vertices[block->id] + static_cast<u32>(block->ins.size());
    for (u32 vertex = first_vertices[block->id]; vertex < terminator_vertex; ++vertex)
      edges.emplace_back(vertex, vertex + 1);
    for (const tac::Block *successor : tac::successor_blocks(fn, block->terminator))
      edges.emplace_back(terminator_vertex, first_vertices[successor->id]);
  }
  bts::RaggedArray<u32> graph(points.size(), edges);
  return {std::move(points), std::move(graph)};
}

} // namespace pepp::tc::regalloc
