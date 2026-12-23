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

#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pepp::tc::ssa {

namespace {
// Returns the target's block. Throws std::logic_error if the function does not contain it.
Block *target_block(const Function &fn, const BlockCall &target) {
  if (!fn.is_valid(target.block)) throw std::logic_error("cfg: a jump target is not a block of the function");
  return target.block;
}

// Returns the blocks targeted by a jump, each once.
std::vector<Block *> unique_successors(const Function &fn, const Jump &jump) {
  std::vector<Block *> ret = successor_blocks(fn, jump);
  std::ranges::sort(ret);
  ret.erase(std::ranges::unique(ret).begin(), ret.end());
  return ret;
}
} // namespace

std::vector<Block *> successor_blocks(const Function &fn, const Jump &jump) {
  std::vector<Block *> ret;
  for (const BlockCall &target : jump.successors()) ret.push_back(target_block(fn, target));
  return ret;
}

std::vector<u32> count_incoming_edges(const Function &fn) {
  std::vector<u32> ret(fn.blocks.size());
  for (const Block *block : fn.blocks)
    for (const BlockCall &target : block->jump.successors()) ++ret[target_block(fn, target)->id];
  return ret;
}

std::vector<Block *> post_order(const Function &fn) {
  return post_order(fn, [&](const Block &block) { return successor_blocks(fn, block.jump); });
}

// Recursion depth would grow with the length of a chain of blocks, so we keep our own stack.
std::vector<Block *> post_order(const Function &fn,
                                const std::function<std::vector<Block *>(const Block &)> &successors) {
  std::vector<Block *> ret;
  if (fn.blocks.empty()) return ret;
  std::vector<bool> seen(fn.blocks.size());
  seen[0] = true;
  struct Step {
    Block *block;
    std::vector<Block *> targets;
    std::size_t next = 0;
  };
  // The path from the start block.
  std::vector<Step> stack{{fn.start(), successors(*fn.start())}};
  while (!stack.empty()) {
    auto &[block, targets, next] = stack.back();
    if (next == targets.size()) {
      ret.push_back(block);
      stack.pop_back();
    } else if (Block *to = targets[next++]; !seen[to->id]) {
      seen[to->id] = true;
      stack.push_back({to, successors(*to)});
    }
  }
  return ret;
}

ControlFlowGraph::ControlFlowGraph(const Function &fn)
    : ControlFlowGraph(fn, [&](const Block &block) { return successor_blocks(fn, block.jump); }) {}

ControlFlowGraph::ControlFlowGraph(const Function &fn,
                                   const std::function<std::vector<Block *>(const Block &)> &successors)
    : rpo(post_order(fn, successors)), _rpo_numbers(fn.blocks.size()) {
  std::ranges::reverse(rpo);
  for (u32 number = 0; number < rpo.size(); ++number) _rpo_numbers[rpo[number]->id] = number;
  // preds() returns layout order, so add the edges in it.
  std::vector<std::pair<u32, Block *>> edges;
  for (Block *block : fn.blocks)
    for (const Block *to : unique_successors(fn, block->jump)) edges.emplace_back(to->id, block);
  _preds = VecGraph<Block *>(fn.blocks.size(), edges);
}

std::span<Block *const> ControlFlowGraph::preds(const Block *block) const { return _preds.successors(block->id); }

std::vector<IncomingEdge> ControlFlowGraph::incoming_edges(const Block *block) const {
  std::vector<IncomingEdge> ret;
  for (Block *pred : preds(block)) {
    const std::span<const BlockCall> successors = pred->jump.successors();
    for (std::size_t i = 0; i < successors.size(); ++i)
      if (successors[i].block == block) ret.push_back({pred, i});
  }
  return ret;
}

bool ControlFlowGraph::is_reachable(const Block *block) const { return rpo_number(block).has_value(); }

std::optional<u32> ControlFlowGraph::rpo_number(const Block *block) const { return _rpo_numbers.at(block->id); }

} // namespace pepp::tc::ssa
