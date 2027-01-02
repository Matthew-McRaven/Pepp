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

#include "core/compile/backend/indexed_address.hpp"
#include <algorithm>
#include <span>
#include "core/compile/ir_tac/memory_access.hpp"

namespace pepp::tc::backend {

std::vector<std::optional<tac::IndexedAddress>> find_indexed_addresses(const tac::Function &fn,
                                                                       const tac::BaseOffsets &base_offsets,
                                                                       const tac::UseDefLists &use_defs) {
  std::vector<std::optional<tac::IndexedAddress>> ret(fn.tmps.size());
  for (const tac::Block *block : fn.blocks)
    for (const tac::Ins &ins : block->ins) {
      const std::optional<tac::IndexedAddress> indexed = tac::indexed_address(ins, base_offsets);
      if (!indexed || use_defs.def_count(ins.to.tmp_id()) != 1) continue;
      const std::span<const tac::Use> uses = use_defs.uses(ins.to.tmp_id());
      const auto is_access = [&](const tac::Use &use) {
        const tac::Ins *user = use.point.ins();
        return user && tac::is_load_or_store_at(*user, ins.to.tmp_id());
      };
      if (!std::ranges::all_of(uses, is_access)) continue;
      // A stored stack address may cost less than its index for several uses, or a use in a block that runs more often.
      else if (tac::base_tmp(indexed->known_address) && (uses.size() != 1 || uses.front().point.block != block))
        continue;
      ret[ins.to.index] = indexed;
    }
  return ret;
}

} // namespace pepp::tc::backend
