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

#include "core/compile/ir_tac/analysis/dominator_tree.hpp"
#include <algorithm>
#include <numeric>
#include <ranges>
#include <utility>

namespace pepp::tc::tac {

namespace {
// A link-eval forest with path compression, over preorder numbers.
class LinkEvalForest {
public:
  explicit LinkEvalForest(u32 size) : _ancestors(size), _labels(size) {
    std::iota(_ancestors.begin(), _ancestors.end(), 0u);
    std::iota(_labels.begin(), _labels.end(), 0u);
  }

  void link(u32 parent, u32 block, u32 semidominator) {
    _ancestors[block] = parent;
    _labels[block] = semidominator;
  }

  // Returns the smallest semidominator from a block up to, but excluding, its root. For a root, returns the block.
  u32 eval(u32 block) {
    for (u32 at = block; !is_root(_ancestors[at]); at = _ancestors[at]) _path.push_back(at);
    for (; !_path.empty(); _path.pop_back()) {
      const u32 at = _path.back(), ancestor = _ancestors[at];
      _labels[at] = std::min(_labels[at], _labels[ancestor]);
      _ancestors[at] = _ancestors[ancestor];
    }
    return _labels[block];
  }

private:
  bool is_root(u32 block) const { return _ancestors[block] == block; }

  // The spanning tree parent of a linked block, until eval() replaces it with a farther ancestor. A root holds itself.
  std::vector<u32> _ancestors;
  // The smallest semidominator from a block up to, but excluding, its entry in _ancestors.
  std::vector<u32> _labels;
  // Scratch stack for eval().
  std::vector<u32> _path;
};

// Returns each block's semidominator, indexed by preorder number.
std::vector<u32> find_semidominators(const SpanningTree &tree, const ControlFlowGraph &cfg) {
  std::vector<u32> ret(tree.blocks.size());
  LinkEvalForest forest(static_cast<u32>(tree.blocks.size()));
  for (u32 block = static_cast<u32>(tree.blocks.size()) - 1; block > 0; --block) {
    ret[block] = tree.parents[block];
    for (const Block *pred : cfg.preds(tree.blocks[block]))
      ret[block] = std::min(ret[block], forest.eval(tree.preorder_numbers[pred->id]));
    forest.link(tree.parents[block], block, ret[block]);
  }
  return ret;
}
} // namespace

// The Semi-NCA algorithm from Georgiadis, "Linear-Time Algorithms for Dominators and Related Problems" (2005).
// Worst-case time is quadratic, reached when the average climb to the nearest common ancestor takes O(n) steps.
DominatorTree::DominatorTree(const Function &fn, const ControlFlowGraph &cfg) : _nodes(fn.blocks.size()) {
  if (fn.blocks.empty()) return;
  const SpanningTree tree = build_spanning_tree(fn);
  const std::vector<u32> semidominators = find_semidominators(tree, cfg);
  // Indexed by preorder number. An idom has a smaller number than its block, so the climb reads only final entries.
  std::vector<u32> idoms(tree.blocks.size());
  for (u32 block = 1; block < idoms.size(); ++block) {
    u32 idom = tree.parents[block];
    while (idom > semidominators[block]) idom = idoms[idom];
    idoms[block] = idom;
    _nodes[tree.blocks[block]->id].idom = tree.blocks[idom];
  }

  // Reverse postorder visits an idom before its blocks, so walking it backward adds each size once it is final.
  for (const Block *block : cfg.rpo | std::views::drop(1) | std::views::reverse)
    _nodes[node(block).idom->id].size += node(block).size;
  // Indexed by Block::id. The preorder number of the block's next child.
  std::vector<u32> next_preorders(fn.blocks.size(), 1);
  for (const Block *block : cfg.rpo | std::views::drop(1)) {
    DominatorTreeNode &child = _nodes[block->id];
    u32 &next = next_preorders[child.idom->id];
    child.level = node(child.idom).level + 1;
    child.preorder = next;
    next += child.size;
    next_preorders[block->id] = child.preorder + 1;
  }

  std::vector<std::pair<u32, Block *>> children;
  for (Block *block : fn.blocks)
    if (const Block *parent = node(block).idom) children.emplace_back(parent->id, block);
  _children = bts::RaggedArray<Block *>(fn.blocks.size(), children);
}

Block *DominatorTree::idom(const Block *block) const { return node(block).idom; }

std::span<Block *const> DominatorTree::children(const Block *block) const { return _children[block->id]; }

u32 DominatorTree::level(const Block *block) const { return node(block).level; }

bool DominatorTree::dominates(const Block *a, const Block *b) const { return a == b || properly_dominates(a, b); }

bool DominatorTree::properly_dominates(const Block *a, const Block *b) const {
  const DominatorTreeNode &above = node(a), &below = node(b);
  return above.preorder < below.preorder && below.preorder < above.preorder + above.size;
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

} // namespace pepp::tc::tac
