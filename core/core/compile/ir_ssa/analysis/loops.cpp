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

#include "core/compile/ir_ssa/analysis/loops.hpp"
#include <algorithm>
#include <limits>
#include <utility>

namespace pepp::tc::ssa {

LoopInfo::LoopInfo(const Function &fn, const ControlFlowGraph &cfg) : _weights(fn.blocks.size(), 1) {
  std::vector<std::pair<u32, Block *>> edges;
  // Indexed by Block::id. Each entry is the header of the last loop found to contain the block.
  std::vector<const Block *> marked(fn.blocks.size(), nullptr);
  std::vector<const Block *> work;
  for (const Block *header : cfg.rpo) {
    for (const Block *pred : cfg.preds(header))
      if (cfg.rpo_number(pred) >= cfg.rpo_number(header)) work.push_back(pred);
    const bool heads_loop = !work.empty();
    // Walk backward from the sources of the back edges. Stop at unreachable blocks and at blocks before the header.
    while (!work.empty()) {
      const Block *block = work.back();
      work.pop_back();
      if (cfg.rpo_number(block) >= cfg.rpo_number(header) && marked[block->id] != header) {
        marked[block->id] = header;
        const auto preds = cfg.preds(block);
        work.insert(work.end(), preds.begin(), preds.end());
      }
    }
    if (heads_loop)
      for (Block *block : fn.blocks)
        if (marked[block->id] == header) {
          edges.emplace_back(header->id, block);
          // Saturate, since a 20th nested loop overflows u64.
          _weights[block->id] = std::min(_weights[block->id], std::numeric_limits<u64>::max() / 10) * 10;
        }
  }
  _blocks = bts::VecGraph<Block *>(fn.blocks.size(), edges);
}

std::span<Block *const> LoopInfo::blocks(const Block *header) const { return _blocks.successors(header->id); }

u64 LoopInfo::loop_weight(const Block *block) const { return _weights.at(block->id); }

void LoopInfo::sort_by_weight(std::span<Block *> blocks) const {
  std::ranges::stable_sort(blocks, {}, [&](const Block *block) { return loop_weight(block); });
}

} // namespace pepp::tc::ssa
