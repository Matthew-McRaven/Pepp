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

#include "core/compile/ssa/analysis/cfg.hpp"
#include <algorithm>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace pepp::tc::ssa {

namespace {
// Returns the target's block. Throws std::logic_error if the function does not contain it.
Block *target_block(const Function &fn, const BlockCall &target) {
  if (!fn.is_valid(target.block)) throw std::logic_error("cfg: a jump target is not a block of the function");
  return target.block;
}

// Returns Jump::successors(). If both targets of a brif are the same block, drops the second target.
std::span<const BlockCall> unique_successors(const Jump &jump) {
  const std::span<const BlockCall> ret = jump.successors();
  const bool repeated = ret.size() == 2 && ret[0].block == ret[1].block;
  return ret.first(repeated ? 1 : ret.size());
}
} // namespace

// Recursion depth would grow with the length of a chain of blocks, so we keep our own stack.
std::vector<Block *> post_order(const Function &fn) {
  std::vector<Block *> ret;
  if (fn.blocks.empty()) return ret;
  std::vector<bool> seen(fn.blocks.size());
  seen[0] = true;
  // The path from the start block, with the index of the next successor to visit at each step.
  std::vector<std::pair<Block *, std::size_t>> stack{{fn.start(), 0}};
  while (!stack.empty()) {
    auto &[block, next] = stack.back();
    const std::span<const BlockCall> successors = block->jump.successors();
    if (next == successors.size()) {
      ret.push_back(block);
      stack.pop_back();
    } else if (Block *to = target_block(fn, successors[next++]); !seen[to->id]) {
      seen[to->id] = true;
      stack.emplace_back(to, 0);
    }
  }
  return ret;
}

ControlFlowGraph::ControlFlowGraph(const Function &fn) : rpo(post_order(fn)) {
  std::ranges::reverse(rpo);
  fill_preds(fn);
}

std::span<Block *const> ControlFlowGraph::preds(const Block *block) const {
  const u32 end = _offsets.at(block->id + 1), begin = _offsets[block->id];
  return std::span(_preds).subspan(begin, end - begin);
}

void ControlFlowGraph::fill_preds(const Function &fn) {
  _offsets.assign(fn.blocks.size() + 1, 0);
  for (const Block *block : fn.blocks)
    for (const BlockCall &target : unique_successors(block->jump)) ++_offsets[target_block(fn, target)->id];
  // Turn each block's count into the end of its predecessors in _preds.
  std::partial_sum(_offsets.begin(), _offsets.end(), _offsets.begin());
  _preds.resize(_offsets.back());
  // Fill _preds from the last block to keep layout order. Each offset ends at its block's first predecessor.
  for (Block *block : fn.blocks | std::views::reverse)
    for (const BlockCall &target : unique_successors(block->jump)) _preds[--_offsets[target.block->id]] = block;
}

} // namespace pepp::tc::ssa
