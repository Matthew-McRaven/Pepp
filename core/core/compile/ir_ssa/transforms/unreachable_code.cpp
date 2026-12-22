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
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"

namespace pepp::tc::ssa {

void remove_unreachable_blocks(Function &fn) {
  std::vector<bool> reachable(fn.blocks.size());
  for (const Block *block : post_order(fn)) reachable[block->id] = true;
  std::erase_if(fn.blocks, [&](const Block *block) { return !reachable[block->id]; });
  for (u32 id = 0; id < fn.blocks.size(); ++id) fn.blocks[id]->id = id;
}

} // namespace pepp::tc::ssa
