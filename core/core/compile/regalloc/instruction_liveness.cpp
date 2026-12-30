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

#include "core/compile/regalloc/instruction_liveness.hpp"
#include <utility>
#include "core/compile/ir_tac/traversal.hpp"

namespace pepp::tc::regalloc {

InstructionLiveness::InstructionLiveness(const tac::Function &fn, const tac::Liveness &liveness)
    : _first_positions(fn.blocks.size()) {
  u32 position_count = 0;
  std::vector<std::pair<u32, tac::TmpID>> edges, entry_edges;
  for (const tac::Block *block : fn.blocks) {
    _first_positions[block->id] = position_count;
    const auto terminator_index = static_cast<u32>(block->ins.size());
    bts::DynamicBitset live = liveness.live_out(block);
    const auto record = [&](u32 index) {
      for (const std::size_t tmp : live.set_bits())
        edges.emplace_back(position_count + index, tac::TmpID{static_cast<u32>(tmp)});
    };

    record(terminator_index);
    tac::for_each_operand(block->terminator, [&](tac::Ref arg) {
      if (arg.is_tmp()) live.set(arg.index);
    });
    for (u32 index = terminator_index; index-- > 0;) {
      const tac::Ins &ins = block->ins[index];
      record(index);
      // Reset the result before setting the operands, since an instruction may read the temporary it writes.
      if (ins.to.is_tmp()) live.reset(ins.to.index);
      tac::for_each_operand(fn, ins, [&](tac::Ref arg) {
        if (arg.is_tmp()) live.set(arg.index);
      });
    }
    for (const std::size_t tmp : liveness.live_in(block).set_bits())
      entry_edges.emplace_back(block->id, tac::TmpID{static_cast<u32>(tmp)});
    position_count += terminator_index + 1;
  }
  _live_after = bts::VecGraph<tac::TmpID>(position_count, edges);
  _live_in = bts::VecGraph<tac::TmpID>(static_cast<u32>(fn.blocks.size()), entry_edges);
}

std::span<const tac::TmpID> InstructionLiveness::live_after(tac::ProgramPoint point) const {
  return _live_after.successors(_first_positions.at(point.block->id) + point.index);
}

std::span<const tac::TmpID> InstructionLiveness::live_in(const tac::Block &block) const {
  return _live_in.successors(block.id);
}

} // namespace pepp::tc::regalloc
