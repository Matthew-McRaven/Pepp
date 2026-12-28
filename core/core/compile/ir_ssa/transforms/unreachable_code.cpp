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

#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/ds/dynamic_bitset.hpp"

namespace pepp::tc::ssa {

void remove_unreachable_blocks(Function &fn) {
  bts::DynamicBitset reachable(fn.blocks.size());
  for (const Block *block : post_order(fn)) reachable.set(block->id);
  std::erase_if(fn.blocks, [&](const Block *block) { return !reachable.test(block->id); });
  renumber_blocks(fn);
}

} // namespace pepp::tc::ssa
