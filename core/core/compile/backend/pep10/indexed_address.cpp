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
#include <algorithm>
#include <span>
#include "core/compile/ir_ssa/memory_access.hpp"

namespace pepp::tc::backend::pep10 {

std::vector<std::optional<ssa::IndexedAddress>> find_indexed_addresses(const ssa::Function &fn,
                                                                       const ssa::BaseOffsets &base_offsets,
                                                                       const ssa::UseDefLists &use_defs) {
  std::vector<std::optional<ssa::IndexedAddress>> ret(fn.tmps.size());
  for (const ssa::Block *block : fn.blocks)
    for (const ssa::Ins &ins : block->ins) {
      const std::optional<ssa::IndexedAddress> indexed = ssa::indexed_address(ins, base_offsets);
      if (!indexed || use_defs.def_count(ins.to.tmp_id()) != 1) continue;
      const std::span<const ssa::Use> uses = use_defs.uses(ins.to.tmp_id());
      const auto is_access = [&](const ssa::Use &use) {
        const ssa::Ins *user = use.point.ins();
        return user && ssa::is_load_or_store_at(*user, ins.to.tmp_id());
      };
      if (!std::ranges::all_of(uses, is_access)) continue;
      // A stored stack address may cost less than its index for several uses, or a use in a block that runs more often.
      else if (ssa::base_tmp(indexed->known_address) && (uses.size() != 1 || uses.front().point.block != block))
        continue;
      ret[ins.to.index] = indexed;
    }
  return ret;
}

} // namespace pepp::tc::backend::pep10
