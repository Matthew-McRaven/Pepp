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

#include "core/compile/backend/pep10/indexed_address.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// Returns the address if the instruction adds a variable to the address of a stack object.
std::optional<IndexedAddress> indexed_address(const ssa::Ins &ins, const ssa::BaseOffsets &base_offsets) {
  if (ins.op.op != ssa::Op::Add || !ins.args[0].is_tmp() || !ins.args[1].is_tmp()) return std::nullopt;
  const ssa::TmpID left = ins.args[0].tmp_id(), right = ins.args[1].tmp_id();
  const ssa::BaseOffset *left_known = base_offsets.find(left), *right_known = base_offsets.find(right);
  if (left_known && !right_known && ssa::base_tmp(*left_known)) return IndexedAddress{*left_known, right};
  else if (right_known && !left_known && ssa::base_tmp(*right_known)) return IndexedAddress{*right_known, left};
  return std::nullopt;
}
} // namespace

std::vector<std::optional<IndexedAddress>> find_indexed_addresses(const ssa::Function &fn,
                                                                  const ssa::BaseOffsets &base_offsets,
                                                                  const ssa::UseDefLists &use_defs) {
  std::vector<std::optional<IndexedAddress>> ret(fn.tmps.size());
  for (const ssa::Block *block : fn.blocks)
    for (const ssa::Ins &ins : block->ins) {
      const bool is_load = ins.op.op == ssa::Op::Load;
      if (!is_load && ins.op.op != ssa::Op::Store) continue;
      const ssa::Ref address = (is_load ? ssa::read_access(ins) : ssa::write_access(ins))->address;
      if (!address.is_tmp()) continue;
      const ssa::TmpID tmp = address.tmp_id();
      // A stored pointer may cost less than its index for several uses, or for a use in a block that runs more often.
      if (use_defs.def_count(tmp) != 1 || use_defs.def_block(tmp) != block || use_defs.uses(tmp).size() != 1) continue;
      else if (const ssa::Ins *definition = use_defs.def_ins(tmp))
        ret[tmp.value] = indexed_address(*definition, base_offsets);
    }
  return ret;
}

} // namespace pepp::tc::backend::pep10
