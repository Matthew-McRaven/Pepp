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
#include "core/ds/dynamic_bitset.hpp"
#include "core/ds/sort_unique.hpp"

namespace pepp::tc::ssa {

namespace {
// Returns the successor's block. Throws std::logic_error if the function does not contain it.
Block *successor_block(const Function &fn, const BlockCall &successor) {
  if (!fn.is_valid(successor.block)) throw std::logic_error("cfg: a successor is not a block of the function");
  return successor.block;
}

// Returns the successors of a terminator, each once.
std::vector<Block *> unique_successors(const Function &fn, const Terminator &terminator) {
  std::vector<Block *> ret = successor_blocks(fn, terminator);
  bts::sort_unique(ret);
  return ret;
}
} // namespace

std::vector<Block *> successor_blocks(const Function &fn, const Terminator &terminator) {
  std::vector<Block *> ret;
  for (const BlockCall &successor : terminator.successors) ret.push_back(successor_block(fn, successor));
  return ret;
}

std::vector<u32> count_incoming_edges(const Function &fn) {
  std::vector<u32> ret(fn.blocks.size());
  for (const Block *block : fn.blocks)
    for (const BlockCall &successor : block->terminator.successors) ++ret[successor_block(fn, successor)->id];
  return ret;
}

std::vector<Block *> post_order(const Function &fn) {
  return post_order(fn, [&](const Block &block) { return successor_blocks(fn, block.terminator); });
}

// Recursion depth would grow with the length of a chain of blocks, so we keep our own stack.
std::vector<Block *> post_order(const Function &fn,
                                const std::function<std::vector<Block *>(const Block &)> &successors) {
  std::vector<Block *> ret;
  if (fn.blocks.empty()) return ret;
  bts::DynamicBitset seen(fn.blocks.size());
  seen.set(0);
  struct Step {
    Block *block;
    std::vector<Block *> successors;
    std::size_t next = 0;
  };
  // The path from the entry block.
  std::vector<Step> stack{{fn.entry(), successors(*fn.entry())}};
  while (!stack.empty()) {
    auto &[block, block_successors, next] = stack.back();
    if (next == block_successors.size()) {
      ret.push_back(block);
      stack.pop_back();
    } else if (Block *to = block_successors[next++]; !seen.test(to->id)) {
      seen.set(to->id);
      stack.push_back({to, successors(*to)});
    }
  }
  return ret;
}

bts::DynamicBitset find_reachable_blocks(const Function &fn) {
  bts::DynamicBitset ret(fn.blocks.size());
  for (const Block *block : post_order(fn)) ret.set(block->id);
  return ret;
}

ControlFlowGraph::ControlFlowGraph(const Function &fn) : rpo(post_order(fn)), _rpo_numbers(fn.blocks.size()) {
  if (rpo.size() != fn.blocks.size()) throw std::logic_error("ControlFlowGraph: the function has an unreachable block");
  std::ranges::reverse(rpo);
  for (u32 number = 0; number < rpo.size(); ++number) _rpo_numbers[rpo[number]->id] = number;
  // preds() returns layout order, so add the edges in it.
  std::vector<std::pair<u32, Block *>> edges;
  for (Block *block : fn.blocks)
    for (const Block *to : unique_successors(fn, block->terminator)) edges.emplace_back(to->id, block);
  _preds = bts::VecGraph<Block *>(fn.blocks.size(), edges);
}

std::span<Block *const> ControlFlowGraph::preds(const Block *block) const { return _preds.successors(block->id); }

std::vector<IncomingEdge> ControlFlowGraph::incoming_edges(const Block *block) const {
  std::vector<IncomingEdge> ret;
  for (Block *pred : preds(block)) {
    const std::span<const BlockCall> successors = pred->terminator.successors;
    for (std::size_t i = 0; i < successors.size(); ++i)
      if (successors[i].block == block) ret.push_back({pred, i});
  }
  return ret;
}

u32 ControlFlowGraph::rpo_number(const Block *block) const { return _rpo_numbers.at(block->id); }

} // namespace pepp::tc::ssa
