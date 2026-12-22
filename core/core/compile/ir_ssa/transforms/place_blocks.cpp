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

#include "core/compile/ir_ssa/transforms/place_blocks.hpp"
#include <algorithm>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"

namespace pepp::tc::ssa {

void place_blocks(Function &fn) {
  if (fn.blocks.empty()) return;
  const ControlFlowGraph cfg(fn);
  const LoopInfo loops(fn, cfg);
  // In reverse postorder, the successor visited last tends to follow its block. Thus post_order() must visit the first
  // target last among equal weights.
  std::vector<Block *> order = post_order(fn, [&](const Block &block) {
    std::vector<Block *> ret = successor_blocks(fn, block.jump);
    std::ranges::reverse(ret);
    std::ranges::stable_sort(ret, {}, [&](const Block *to) { return loops.loop_weight(to); });
    return ret;
  });
  std::ranges::reverse(order);
  fn.blocks = std::move(order);
  renumber_blocks(fn);
}

} // namespace pepp::tc::ssa
