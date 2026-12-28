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

#include "core/compile/ir_ssa/transforms/simplify_cfg.hpp"
#include <span>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"

namespace pepp::tc::ssa {
namespace {

// Replaces the parameters of blocks with one incoming edge, and returns the number replaced. Copies rather than
// substitutes, since a constant argument has no class and a `switch` tests only a temporary.
u64 replace_params(Function &fn, std::span<const u32> incoming) {
  u64 ret = 0;
  for (Block *block : fn.blocks)
    for (BlockCall &successor : block->terminator.successors) {
      Block &to = *successor.block;
      if (incoming[to.id] != 1) continue;
      const std::vector<Ins> copies = sequence_copies(fn, to.params, successor.args);
      to.ins.insert(to.ins.begin(), copies.begin(), copies.end());
      ret += to.params.size();
      to.params.clear();
      successor.args.clear();
    }
  return ret;
}

// Merges each block with one incoming edge into its predecessor if that edge is a `jump`, and returns the number
// merged. Must run after replace_params(), since merging drops parameters. Callers must remove the merged blocks.
u64 merge_blocks(Function &fn, std::span<const u32> incoming) {
  u64 ret = 0;
  for (Block *block : fn.blocks)
    while (block->terminator.op == TerminatorOp::Jump &&
           incoming[block->terminator.successors.front().block->id] == 1) {
      // The entry block has no predecessor, so a reachable block's only incoming edge is never its own.
      Block &next = *block->terminator.successors.front().block;
      block->ins.insert(block->ins.end(), next.ins.begin(), next.ins.end());
      // Moving the successor's terminator changes only the source of each edge, so the counts need no update.
      block->terminator = std::exchange(next.terminator, {});
      ++ret;
    }
  return ret;
}

} // namespace

void simplify_cfg(Function &fn, const Module &, PassContext &context) {
  // Remove unreachable blocks first, since count_incoming_edges() also counts their edges.
  remove_unreachable_blocks(fn);
  const std::vector<u32> incoming = count_incoming_edges(fn);
  const u64 params_removed = replace_params(fn, incoming);
  const u64 merged = merge_blocks(fn, incoming);
  context.count(fn, SimplifyCFGCounter::BlockParamsRemoved, params_removed);
  context.count(fn, SimplifyCFGCounter::BlocksMerged, merged);
  remove_unreachable_blocks(fn);
}

} // namespace pepp::tc::ssa
