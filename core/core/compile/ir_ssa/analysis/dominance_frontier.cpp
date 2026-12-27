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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_ssa/analysis/dominance_frontier.hpp"
#include <utility>
#include <vector>

namespace pepp::tc::ssa {

DominanceFrontier::DominanceFrontier(const Function &fn, const ControlFlowGraph &cfg, const DominatorTree &tree) {
  std::vector<std::pair<u32, Block *>> edges;
  // The last block added to each frontier, indexed by Block::id.
  std::vector<const Block *> added(fn.blocks.size(), nullptr);
  for (Block *block : fn.blocks)
    for (const Block *pred : cfg.preds(block)) {
      if (!cfg.is_reachable(pred)) continue;
      // Stop at a frontier already holding the block. An earlier predecessor's walk already added the block to that
      // frontier and to each frontier above it.
      for (const Block *runner = pred;
           runner && added[runner->id] != block && !tree.properly_dominates(runner, block);
           runner = tree.idom(runner)) {
        edges.emplace_back(runner->id, block);
        added[runner->id] = block;
      }
    }
  _frontiers = bts::VecGraph<Block *>(fn.blocks.size(), edges);
}

std::span<Block *const> DominanceFrontier::find(const Block *block) const { return _frontiers.successors(block->id); }

} // namespace pepp::tc::ssa
