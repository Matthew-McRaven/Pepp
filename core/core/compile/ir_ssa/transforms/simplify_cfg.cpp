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
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by SimplifyCFGCounter minus first_pass_counter.
constexpr std::array<std::string_view, 3> counter_names{"block_params_removed", "blocks_merged", "jumps_replaced"};
static_assert(counter_names.size() == std::to_underlying(SimplifyCFGCounter::Count) - first_pass_counter,
              "simplify_cfg: name every SimplifyCFGCounter");

// Replaces the parameters of each block with one incoming edge by copies of the edge's arguments, and returns the
// number replaced. We keep the uses of a parameter, since an argument may be a constant, which has no class, and a
// `switch` tests only a temporary.
u64 replace_params(Function &fn, std::span<const u32> incoming) {
  u64 ret = 0;
  for (Block *block : fn.blocks)
    for (BlockCall &target : block->jump.successors()) {
      Block &to = *target.block;
      if (incoming[to.id] != 1) continue;
      const std::vector<Ins> copies = sequence_copies(fn, to.params, target.args);
      to.ins.insert(to.ins.begin(), copies.begin(), copies.end());
      ret += to.params.size();
      to.params.clear();
      target.args.clear();
    }
  return ret;
}

// Merges each block with one incoming edge into its predecessor if that edge is a `jump`, and returns the number
// merged. Leaves merged blocks unreachable for the caller to remove. Must run after replace_params(), since merging
// drops parameters.
u64 merge_blocks(Function &fn, std::span<const u32> incoming) {
  u64 ret = 0;
  for (Block *block : fn.blocks)
    while (block->jump.op == JumpOp::Jump && incoming[block->jump.targets.front().block->id] == 1) {
      // No jump may target the start block, so a block whose only incoming edge is its own is unreachable. The
      // successor is therefore another block.
      Block &next = *block->jump.targets.front().block;
      block->ins.insert(block->ins.end(), next.ins.begin(), next.ins.end());
      // Moving the successor's jump changes only the source of each edge, so the counts need no update.
      block->jump = std::exchange(next.jump, {});
      ++ret;
    }
  return ret;
}

bool is_empty(const Block &block) {
  return block.params.empty() && std::ranges::all_of(block.ins, [](const Ins &ins) { return ins.op.op == Op::Nop; });
}

bool is_conditional(const Jump &jump) { return jump.op == JumpOp::Brif || jump.op == JumpOp::Switch; }

// Returns a `jump` to the block if the targets of a `brif` or `switch` are all one block with equal arguments, or the
// shared jump if they are empty blocks. Returns nullopt for any other jump. We reject empty targets ending in a `brif`
// or `switch`, since simplify_cfg() would replace a `brif` with an equal one forever.
std::optional<Jump> replacement_jump(const Jump &jump) {
  if (!is_conditional(jump)) return std::nullopt;
  const std::span<const BlockCall> targets = jump.successors();
  const BlockCall &first = targets.front();
  const Jump &next = first.block->jump;
  if (std::ranges::all_of(targets, [&](const BlockCall &target) { return target == first; }))
    return Jump{JumpOp::Jump, {}, {first}};
  else if (!is_conditional(next) && std::ranges::all_of(targets, [&](const BlockCall &target) {
             return is_empty(*target.block) && target.block->jump == next;
           }))
    return next;
  return std::nullopt;
}

u64 replace_jumps(Function &fn) {
  u64 ret = 0;
  for (Block *block : fn.blocks)
    if (std::optional<Jump> jump = replacement_jump(block->jump)) {
      block->jump = std::move(*jump);
      ++ret;
    }
  return ret;
}

} // namespace

std::string_view simplify_cfg_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

void simplify_cfg(Function &fn, PassContext *context) {
  u64 merged = 0;
  u64 replaced = 0;
  do {
    // Remove unreachable blocks first, since count_incoming_edges() also counts their edges.
    remove_unreachable_blocks(fn);
    const std::vector<u32> incoming = count_incoming_edges(fn);
    const u64 params_removed = replace_params(fn, incoming);
    merged = merge_blocks(fn, incoming);
    replaced = replace_jumps(fn);
    if (context) {
      context->count(fn, std::to_underlying(SimplifyCFGCounter::BlockParamsRemoved), params_removed);
      context->count(fn, std::to_underlying(SimplifyCFGCounter::BlocksMerged), merged);
      context->count(fn, std::to_underlying(SimplifyCFGCounter::JumpsReplaced), replaced);
    }
  } while (merged || replaced);
}

} // namespace pepp::tc::ssa
