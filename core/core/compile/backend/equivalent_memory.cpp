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

#include "core/compile/backend/equivalent_memory.hpp"
#include <algorithm>
#include "core/compile/ir_tac/memory_access.hpp"

namespace pepp::tc::backend {

namespace {
bool can_read_from_memory(const tac::Function &fn, const tac::Use &use, tac::TmpID tmp, u32 register_size_in_bytes) {
  const tac::Ref ref = tac::Ref::tmp(tmp);
  const tac::Ins *user = use.point.ins();
  if (use.kind == tac::UseKind::SuccessorArgument) return false;
  // For an aggregate result, the operand of a Ret is an address.
  else if (!user) return use.point.block->terminator.op != tac::TerminatorOp::Ret || !fn.signature.result.aggregate;
  switch (user->op.opcode) {
  // A target may have no mode that reads through a pointer in memory.
  case tac::Opcode::Load: [[fallthrough]];
  case tac::Opcode::Blit: return false;
  // A wider store copies one register at a time, so it may overwrite source bytes before reading them.
  case tac::Opcode::Store:
    return user->args[1] != ref && tac::size_of(fn.tmps[tmp.value].cls) <= register_size_in_bytes;
  case tac::Opcode::Call: {
    const tac::CallSite &call = tac::call_site(fn, *user);
    for (std::size_t i = 0; i < call.args.size(); ++i)
      if (call.args[i] == ref && call.signature.params[i].is_byval()) return false;
    return user->args[0] != ref;
  }
  default: return true;
  }
}

bool may_write_memory(const tac::Ins &ins) {
  switch (ins.op.opcode) {
  case tac::Opcode::Store: [[fallthrough]];
  case tac::Opcode::Blit: [[fallthrough]];
  case tac::Opcode::Call: [[fallthrough]];
  case tac::Opcode::Vaarg: [[fallthrough]];
  case tac::Opcode::Vastart: return true;
  default: return false;
  }
}
} // namespace

std::vector<std::optional<tac::BaseOffset>> find_equivalent_memory(const tac::Function &fn,
                                                                   const tac::BaseOffsets &base_offsets,
                                                                   const tac::UseDefLists &use_defs,
                                                                   u32 register_size_in_bytes) {
  std::vector<std::optional<tac::BaseOffset>> ret(fn.tmps.size());
  for (const tac::Block *block : fn.blocks) {
    // The index of the first later instruction that may write memory, or of the terminator if there is none.
    u32 next_write = static_cast<u32>(block->ins.size());
    for (u32 i = next_write; i-- > 0;) {
      const tac::Ins &ins = block->ins[i];
      if (ins.op.opcode == tac::Opcode::Load && !tac::is_volatile(ins.op) && !tac::is_extending(ins) &&
          use_defs.def_count(ins.to.tmp_id()) == 1) {
        // The instruction at next_write may use the value, since it reads its operands before writing.
        const auto can_read_source = [&](const tac::Use &use) {
          return use.point.block == block && use.point.index > i && use.point.index <= next_write &&
                 can_read_from_memory(fn, use, ins.to.tmp_id(), register_size_in_bytes);
        };
        if (std::ranges::all_of(use_defs.uses(ins.to.tmp_id()), can_read_source))
          ret[ins.to.index] = base_offsets.find(ins.args[0]);
      }
      if (may_write_memory(ins)) next_write = i;
    }
  }
  return ret;
}

} // namespace pepp::tc::backend
