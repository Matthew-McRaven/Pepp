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
#include "core/compile/ir_ssa/memory_access.hpp"

namespace pepp::tc::backend {

namespace {
bool can_read_from_memory(const ssa::Function &fn, const ssa::Use &use, ssa::TmpID tmp, u32 register_size_in_bytes) {
  const ssa::Ref ref = ssa::Ref::tmp(tmp);
  const ssa::Ins *user = use.point.ins();
  if (use.kind == ssa::UseKind::SuccessorArgument) return false;
  // For an aggregate result, the operand of a Ret is an address.
  else if (!user) return use.point.block->terminator.op != ssa::TerminatorOp::Ret || !fn.signature.result.aggregate;
  switch (user->op.opcode) {
  // A target may have no mode that reads through a pointer in memory.
  case ssa::Opcode::Load: [[fallthrough]];
  case ssa::Opcode::Blit: return false;
  // A wider store copies one register at a time, so it may overwrite source bytes before reading them.
  case ssa::Opcode::Store:
    return user->args[1] != ref && ssa::size_of(fn.tmps[tmp.value].cls) <= register_size_in_bytes;
  case ssa::Opcode::Call: {
    const ssa::CallSite &call = ssa::call_site(fn, *user);
    for (std::size_t i = 0; i < call.args.size(); ++i)
      if (call.args[i] == ref && call.signature.params[i].is_byval()) return false;
    return user->args[0] != ref;
  }
  default: return true;
  }
}

bool may_write_memory(const ssa::Ins &ins) {
  switch (ins.op.opcode) {
  case ssa::Opcode::Store: [[fallthrough]];
  case ssa::Opcode::Blit: [[fallthrough]];
  case ssa::Opcode::Call: [[fallthrough]];
  case ssa::Opcode::Vaarg: [[fallthrough]];
  case ssa::Opcode::Vastart: return true;
  default: return false;
  }
}
} // namespace

std::vector<std::optional<ssa::BaseOffset>> find_equivalent_memory(const ssa::Function &fn,
                                                                   const ssa::BaseOffsets &base_offsets,
                                                                   const ssa::UseDefLists &use_defs,
                                                                   u32 register_size_in_bytes) {
  std::vector<std::optional<ssa::BaseOffset>> ret(fn.tmps.size());
  for (const ssa::Block *block : fn.blocks) {
    // The index of the first later instruction that may write memory, or of the terminator if there is none.
    u32 next_write = static_cast<u32>(block->ins.size());
    for (u32 i = next_write; i-- > 0;) {
      const ssa::Ins &ins = block->ins[i];
      if (ins.op.opcode == ssa::Opcode::Load && !ssa::is_volatile(ins.op) && !ssa::is_extending(ins) &&
          use_defs.def_count(ins.to.tmp_id()) == 1) {
        // The instruction at next_write may use the value, since it reads its operands before writing.
        const auto can_read_source = [&](const ssa::Use &use) {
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
