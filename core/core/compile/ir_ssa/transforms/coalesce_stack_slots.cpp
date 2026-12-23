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

#include "core/compile/ir_ssa/transforms/coalesce_stack_slots.hpp"
#include <algorithm>
#include <array>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/analysis/stack_lifetime.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/traversal.hpp"
#include "core/math/geom/interval.hpp"

namespace pepp::tc::ssa {
namespace {

// Indexed by CoalesceStackSlotsCounter minus first_pass_counter.
constexpr std::array<std::string_view, 3> counter_names{"stores_removed", "slots_fused", "blits_removed"};
static_assert(counter_names.size() == std::to_underlying(CoalesceStackSlotsCounter::Count) - first_pass_counter,
              "coalesce_stack_slots: name every CoalesceStackSlotsCounter");

constexpr Ins nop{Op::Nop, ValueClass::I16};

// A blit whose source and destination lie in stack slots.
struct SlotBlit {
  InsSite site;
  SlotOffset source;
  SlotOffset destination;
  // In bytes.
  u32 size;
};

// Returns a graph built by a depth-first search which visits successors in order of increasing loop weight, after porec
// in QBE's cfg.c. Reverse postorder then numbers a loop's body before its exit, so a live range spanning the body stops
// before the exit.
ControlFlowGraph loop_weight_ordered_cfg(const Function &fn, const LoopInfo &loops) {
  return ControlFlowGraph(fn, [&](const Block &block) {
    std::vector<Block *> ret = successor_blocks(fn, block.jump);
    std::ranges::stable_sort(ret, {}, [&](const Block *successor) { return loops.loop_weight(successor); });
    return ret;
  });
}

// Overwrites the instruction at a site with a Nop.
void overwrite_with_nop(Function &fn, const InsSite &site) { fn.blocks[site.block->id]->ins[site.index] = nop; }

// Returns each blit between stack slots, except the dead stores.
std::vector<SlotBlit> find_slot_blits(const Function &fn, const StackLifetime &lifetime) {
  std::vector<SlotBlit> ret;
  for (const Block *block : fn.blocks)
    for (u32 i = 0; i < block->ins.size(); ++i) {
      const Ins &ins = block->ins[i];
      if (ins.op.op != Op::Blit) continue;
      const auto source = lifetime.find_slot(ins.args[0]);
      const auto destination = lifetime.find_slot(ins.args[1]);
      const InsSite site{block, i};
      if (source && destination && !std::ranges::contains(lifetime.dead_stores(), site))
        ret.push_back({site, *source, *destination, ins.op.size()});
    }
  return ret;
}

// Returns true if fusing two slots would make the regions of a blit between them overlap partly. A blit's regions must
// be disjoint or equal.
bool blit_forbids_fusing(const std::vector<SlotBlit> &blits, u32 first, u32 second) {
  return std::ranges::any_of(blits, [&](const SlotBlit &blit) {
    const u32 from = blit.source.slot, to = blit.destination.slot;
    if (!(from == first && to == second) && !(from == second && to == first)) return false;
    // Subtract as u64, since the difference of two i64 may overflow.
    const auto [low, high] = std::minmax(blit.source.offset, blit.destination.offset);
    const u64 distance = static_cast<u64>(high) - static_cast<u64>(low);
    return distance != 0 && distance < blit.size;
  });
}

// Returns the slots with a nonempty live range, divided into groups which can each share one alloc. The first slot of a
// group is its largest.
std::vector<std::vector<u32>> group_slots(std::span<const StackSlot> slots, const std::vector<SlotBlit> &blits) {
  std::vector<u32> order;
  for (u32 slot = 0; slot < slots.size(); ++slot)
    if (slots[slot].live_range.valid()) order.push_back(slot);
  // Sort by decreasing size, so that the first slot of each group is large enough for every member. Ties sort by the
  // start of the live range and then TmpID.
  std::ranges::sort(order, {}, [&](u32 slot) {
    return std::tuple(-static_cast<i64>(slots[slot].size), slots[slot].live_range.lower(), slots[slot].alloc.value);
  });

  std::vector<std::vector<u32>> ret;
  for (const u32 slot : order) {
    const auto accepts = [&](const std::vector<u32> &group) {
      return std::ranges::none_of(group, [&](u32 member) {
        return pepp::core::intersects(slots[slot].live_range, slots[member].live_range) ||
               blit_forbids_fusing(blits, slot, member);
      });
    };
    if (const auto group = std::ranges::find_if(ret, accepts); group != ret.end()) group->push_back(slot);
    else ret.push_back({slot});
  }
  return ret;
}

// Returns each slot's leader, i.e., the first slot of its group, whose address every member takes. Indexed like the
// slots. A slot outside all groups leads itself.
std::vector<u32> find_leaders(std::size_t slot_count, const std::vector<std::vector<u32>> &groups) {
  std::vector<u32> ret(slot_count);
  std::iota(ret.begin(), ret.end(), u32{0});
  for (const auto &group : groups)
    for (const u32 slot : group) ret[slot] = group.front();
  return ret;
}

// Overwrites with a Nop each blit which is an identity copy after fusing, and returns the count.
u32 remove_identity_blits(Function &fn, const std::vector<SlotBlit> &blits, const std::vector<u32> &leaders) {
  u32 ret = 0;
  for (const SlotBlit &blit : blits)
    if (leaders[blit.source.slot] == leaders[blit.destination.slot] && blit.source.offset == blit.destination.offset) {
      overwrite_with_nop(fn, blit.site);
      ++ret;
    }
  return ret;
}

// Keeps one alloc per group, the leader's, with the group's largest alignment. Moves it to the position of the group's
// earliest alloc, so that it precedes every use.
void fuse_allocs(Function &fn, std::span<const StackSlot> slots, const std::vector<std::vector<u32>> &groups) {
  std::vector<Ins> &ins = fn.start()->ins;
  for (const auto &group : groups) {
    const auto in_group = [&](const Ins &candidate) {
      return candidate.op.op == Op::Alloc &&
             std::ranges::any_of(group, [&](u32 slot) { return slots[slot].alloc == candidate.to.tmp_id(); });
    };
    const auto earliest = std::ranges::find_if(ins, in_group);
    Ins fused = *std::ranges::find(ins, Ref::tmp(slots[group.front()].alloc), &Ins::to);
    u32 alignment = 1;
    for (auto it = earliest; it != ins.end(); ++it) {
      if (!in_group(*it)) continue;
      alignment = std::max(alignment, it->op.alignment());
      *it = nop;
    }
    fused.op = Operation::alloc(alignment);
    *earliest = fused;
  }
}

// Replaces each fused slot's address with its leader's in all operands and ret values, in unreachable blocks too. No
// block argument holds a slot's address, since passing one makes the slot escape.
void replace_addresses(Function &fn, std::span<const StackSlot> slots, const std::vector<u32> &leaders) {
  // Indexed by TmpID. Null for a temporary without a replacement.
  std::vector<Ref> replacements(fn.tmps.size());
  for (u32 slot = 0; slot < slots.size(); ++slot)
    if (leaders[slot] != slot) replacements[slots[slot].alloc.value] = Ref::tmp(slots[leaders[slot]].alloc);
  const auto replace = [&](Ref &arg) {
    if (arg.is_tmp() && replacements[arg.index]) arg = replacements[arg.index];
  };
  for (Block *block : fn.blocks) {
    for (Ins &ins : block->ins) for_each_operand(fn, ins, replace);
    replace(block->jump.arg);
  }
}

} // namespace

std::string_view coalesce_stack_slots_counter_name(u32 index) noexcept {
  return pass_counter_name(counter_names, index);
}

void coalesce_stack_slots(Function &fn, const c::DataLayout &layout, PassContext *context) {
  const ControlFlowGraph cfg(fn);
  const BaseOffsets offsets(fn, cfg, UseDefLists(fn));
  const AliasAnalysis aliases(fn, offsets, layout);
  // Numbering a loop's body before its exit shortens the live ranges. StackLifetime needs loops built from the same
  // graph.
  const ControlFlowGraph lifetime_cfg = loop_weight_ordered_cfg(fn, LoopInfo(fn, cfg));
  const LoopInfo lifetime_loops(fn, lifetime_cfg);
  const StackLifetime lifetime(fn, lifetime_cfg, lifetime_loops, offsets, aliases);
  const std::vector<SlotBlit> blits = find_slot_blits(fn, lifetime);
  const std::vector<std::vector<u32>> groups = group_slots(lifetime.slots(), blits);
  const std::vector<u32> leaders = find_leaders(lifetime.slots().size(), groups);

  // Read every analysis before editing the function, since edits invalidate the analyses.
  for (const InsSite &site : lifetime.dead_stores()) overwrite_with_nop(fn, site);
  const u32 blits_removed = remove_identity_blits(fn, blits, leaders);
  fuse_allocs(fn, lifetime.slots(), groups);
  replace_addresses(fn, lifetime.slots(), leaders);

  if (!context) return;
  u32 slots_fused = 0;
  for (u32 slot = 0; slot < leaders.size(); ++slot) slots_fused += leaders[slot] != slot;
  context->count(fn, std::to_underlying(CoalesceStackSlotsCounter::StoresRemoved), lifetime.dead_stores().size());
  context->count(fn, std::to_underlying(CoalesceStackSlotsCounter::SlotsFused), slots_fused);
  context->count(fn, std::to_underlying(CoalesceStackSlotsCounter::BlitsRemoved), blits_removed);
}

} // namespace pepp::tc::ssa
