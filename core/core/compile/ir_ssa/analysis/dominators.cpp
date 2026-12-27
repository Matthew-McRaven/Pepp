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

#include "core/compile/ir_ssa/analysis/dominators.hpp"
#include <ranges>
#include <utility>

namespace pepp::tc::ssa {

// From Cooper, Harvey and Kennedy, "A Simple, Fast Dominance Algorithm".
DominatorTree::DominatorTree(const Function &fn, const ControlFlowGraph &cfg) : _nodes(fn.blocks.size()) {
  bool changed;
  do {
    changed = false;
    for (Block *block : cfg.rpo | std::views::drop(1)) {
      Block *idom = nullptr;
      // Skip predecessors with no idom yet, except the start block.
      for (Block *pred : cfg.preds(block))
        if (node(pred).idom || pred == fn.start()) idom = intersect(cfg, idom, pred);
      if (idom != node(block).idom) {
        _nodes[block->id].idom = idom;
        changed = true;
      }
    }
  } while (changed);

  // Reverse postorder visits a block after its idom, whose level is therefore already set.
  for (const Block *block : cfg.rpo | std::views::drop(1))
    _nodes[block->id].level = node(node(block).idom).level + 1;

  std::vector<std::pair<u32, Block *>> edges;
  for (Block *block : fn.blocks)
    if (const Block *parent = node(block).idom) edges.emplace_back(parent->id, block);
  _children = bts::VecGraph<Block *>(fn.blocks.size(), edges);
}

Block *DominatorTree::intersect(const ControlFlowGraph &cfg, Block *a, Block *b) const {
  if (!a) return b;
  while (a != b) {
    if (cfg.rpo_number(a) < cfg.rpo_number(b)) std::swap(a, b);
    while (cfg.rpo_number(a) > cfg.rpo_number(b)) a = node(a).idom;
  }
  return a;
}

Block *DominatorTree::idom(const Block *block) const { return node(block).idom; }

std::span<Block *const> DominatorTree::children(const Block *block) const { return _children.successors(block->id); }

u32 DominatorTree::level(const Block *block) const { return node(block).level; }

bool DominatorTree::dominates(const Block *a, const Block *b) const { return a == b || properly_dominates(a, b); }

bool DominatorTree::properly_dominates(const Block *a, const Block *b) const {
  // The start block and unreachable blocks have no proper dominator.
  if (a == b || !idom(b)) return false;
  // A proper dominator has a smaller level, so stop climbing at the first argument's level.
  while (level(b) > level(a)) b = idom(b);
  return a == b;
}

const Block *DominatorTree::find_nearest_common_dominator(const Block *a, const Block *b) const {
  if (!a) return b;
  else if (!b) return a;
  while (level(a) > level(b)) a = idom(a);
  while (level(b) > level(a)) b = idom(b);
  while (a != b) {
    a = idom(a);
    b = idom(b);
  }
  return a;
}

} // namespace pepp::tc::ssa
