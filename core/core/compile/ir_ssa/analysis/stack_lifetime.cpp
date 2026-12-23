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

#include "core/compile/ir_ssa/analysis/stack_lifetime.hpp"
#include <algorithm>
#include <optional>
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

// A u64 holds one bit for each byte of a slot.
constexpr i64 max_slot_size = 64;

// Returns a flag for each temporary, indexed by TmpID. The flag is true if a volatile load or store accesses memory
// based on the temporary.
std::vector<bool> find_volatile_bases(const Function &fn, const BaseOffsets &offsets) {
  std::vector<bool> ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (is_volatile(ins.op))
        if (const auto address = offsets.resolve(ins.args[ins.op.op == Op::Store ? 1 : 0]))
          ret[base_tmp(*address).value] = true;
  return ret;
}

// Returns the slots allocated by the start block, each with an empty live range.
std::vector<StackSlot> find_slots(const Function &fn, const BaseOffsets &offsets, const AliasAnalysis &aliases) {
  const std::vector<bool> volatile_bases = find_volatile_bases(fn, offsets);
  std::vector<StackSlot> ret;
  for (const Ins &ins : fn.start()->ins) {
    if (ins.op.op != Op::Alloc) continue;
    const TmpID alloc = ins.to.tmp_id();
    const i64 size = integer_constant(fn, ins.args[0]).value_or(0);
    if (size >= 1 && size <= max_slot_size && !aliases.escapes({alloc, 0}) && !volatile_bases[alloc.value])
      ret.push_back({alloc, static_cast<u32>(size)});
  }
  return ret;
}

// Returns the positions of each block, indexed by reverse postorder number.
std::vector<pepp::core::Interval<u32>> number_positions(const ControlFlowGraph &cfg) {
  std::vector<pepp::core::Interval<u32>> ret;
  u32 next = 0;
  for (const Block *block : cfg.rpo) {
    const u32 count = 2 * static_cast<u32>(block->ins.size() + 1);
    ret.emplace_back(next, next + count - 1);
    next += count;
  }
  return ret;
}

// Returns the mask of a slot's bytes accessed at an offset from the start of the slot. Bit i stands for byte i.
u64 accessed_bytes(i64 offset, u64 size, u32 slot_size) {
  // Negate as u64, since -INT64_MIN overflows.
  const u64 before = offset < 0 ? 0 - static_cast<u64>(offset) : 0;
  const u64 first = offset < 0 ? 0 : static_cast<u64>(offset);
  if (before >= size || first >= slot_size) return 0;
  return bits::mask_bits(static_cast<u8>(std::min<u64>(size - before, slot_size - first))) << first;
}

// Returns one mask per slot of the bytes written by stores and blits in reachable blocks. Indexed like the slots.
std::vector<u64> find_written_bytes(const ControlFlowGraph &cfg, const StackLifetime &lifetime) {
  std::vector<u64> ret(lifetime.slots().size());
  const auto record = [&](Ref address, u64 size) {
    if (const auto at = lifetime.find_slot(address))
      ret[at->slot] |= accessed_bytes(at->offset, size, lifetime.slots()[at->slot].size);
  };
  for (const Block *block : cfg.rpo)
    for (const Ins &ins : block->ins)
      if (ins.op.op == Op::Store) record(ins.args[1], load_store_size(ins));
      else if (ins.op.op == Op::Blit) record(ins.args[1], ins.op.size());
  return ret;
}

// A store reached by the walk while no byte of its slot is live.
struct DeadStoreCandidate {
  u32 slot;
  u32 position;
  InsSite site;
};

// The backward walk over the blocks of a function.
struct LifetimeWalk {
  const Function &fn;
  const ControlFlowGraph &cfg;
  const LoopInfo &loops;
  const StackLifetime &lifetime;
  std::vector<StackSlot> &slots;
  // Indexed by reverse postorder number.
  std::vector<pepp::core::Interval<u32>> positions;
  // Indexed like slots. Bit i is set if a store or blit writes byte i of the slot. Reading any other byte gives an
  // unspecified value, so read_bytes() never marks it live.
  std::vector<u64> written;
  // Indexed like slots. Bit i is set if byte i of the slot is live at the walk's position.
  std::vector<u64> live;
  std::vector<DeadStoreCandidate> candidates{};

  void extend(u32 slot, u32 position) {
    slots[slot].live_range = pepp::core::hull(slots[slot].live_range, pepp::core::Interval<u32>(position));
  }

  void read_bytes(u32 slot, u64 bytes, u32 position) {
    live[slot] |= bytes & written[slot];
    if (live[slot]) extend(slot, position);
  }

  void read_slot(u32 slot, u32 position) {
    read_bytes(slot, bits::mask_bits(static_cast<u8>(slots[slot].size)), position);
  }

  // A StructArgument and the Ret of an aggregate copy a whole object, so both read every byte of the slot.
  void read_slot(Ref address, u32 position) {
    if (const auto at = lifetime.find_slot(address)) read_slot(at->slot, position);
  }

  void read(Ref address, u64 size, u32 position) {
    if (const auto at = lifetime.find_slot(address))
      read_bytes(at->slot, accessed_bytes(at->offset, size, slots[at->slot].size), position);
  }

  void write(Ref address, u64 size, u32 position, InsSite site) {
    const auto at = lifetime.find_slot(address);
    if (!at) return;
    else if (live[at->slot]) {
      extend(at->slot, position);
      live[at->slot] &= ~accessed_bytes(at->offset, size, slots[at->slot].size);
    } else candidates.push_back({at->slot, position, site});
  }

  // Makes each slot live at the block's end if its range holds the start of a later successor.
  void read_live_out(const Block &block, std::size_t number) {
    std::ranges::fill(live, 0);
    // Skip a successor at or before the block in reverse postorder, i.e., the target of a back edge. The extension over
    // the whole loop at that header covers the edge.
    for (const BlockCall &target : block.jump.successors()) {
      const u32 successor = cfg.rpo_number(target.block).value();
      for (u32 slot = 0; slot < slots.size(); ++slot)
        if (successor > number && pepp::core::contains(slots[slot].live_range, positions[successor].lower()))
          read_slot(slot, positions[number].upper());
    }
  }

  // Walks the jump and instructions of a block from the bottom up.
  void walk_block(const Block &block, std::size_t number) {
    const u32 first = positions[number].lower();
    const auto read_position = [first](std::size_t index) { return first + 2 * static_cast<u32>(index); };
    if (block.jump.op == JumpOp::Ret && fn.signature.result.aggregate)
      read_slot(block.jump.arg, read_position(block.ins.size()));
    for (std::size_t i = block.ins.size(); i > 0; --i) {
      const Ins &ins = block.ins[i - 1];
      const u32 position = read_position(i - 1);
      const InsSite site{&block, static_cast<u32>(i - 1)};
      switch (ins.op.op) {
      case Op::Load: read(ins.args[0], load_store_size(ins), position); break;
      case Op::Store: write(ins.args[1], load_store_size(ins), position + 1, site); break;
      // A blit reads its source before writing its destination, so the walk meets the write first.
      case Op::Blit:
        write(ins.args[1], ins.op.size(), position + 1, site);
        read(ins.args[0], ins.op.size(), position);
        break;
      case Op::Call: {
        const CallSite &call = fn.calls[ins.args[1].index];
        for (std::size_t arg = 0; arg < call.args.size(); ++arg)
          if (call.signature.params[arg].purpose == ArgumentPurpose::StructArgument)
            read_slot(call.args[arg], position);
        break;
      }
      default: break;
      }
    }
  }

  // Extends each slot live at the block's start, over the whole loop if the block heads one.
  void extend_live_in(const Block &block, std::size_t number) {
    for (u32 slot = 0; slot < slots.size(); ++slot)
      if (live[slot]) {
        extend(slot, positions[number].lower());
        for (const Block *member : loops.blocks(&block))
          extend(slot, positions[cfg.rpo_number(member).value()].upper());
      }
  }
};

} // namespace

std::optional<SlotOffset> StackLifetime::find_slot(Ref address) const {
  const auto resolved = _offsets.resolve(address);
  if (!resolved) return std::nullopt;
  const std::optional<u32> slot = _slot_indices[base_tmp(*resolved).value];
  if (!slot) return std::nullopt;
  return SlotOffset{*slot, resolved->offset};
}

StackLifetime::StackLifetime(const Function &fn, const ControlFlowGraph &cfg, const LoopInfo &loops,
                             const BaseOffsets &offsets, const AliasAnalysis &aliases)
    : _offsets(offsets), _slots(find_slots(fn, offsets, aliases)), _slot_indices(fn.tmps.size()) {
  for (u32 slot = 0; slot < _slots.size(); ++slot) _slot_indices[_slots[slot].alloc.value] = slot;
  LifetimeWalk walk{fn,
                    cfg,
                    loops,
                    *this,
                    _slots,
                    number_positions(cfg),
                    find_written_bytes(cfg, *this),
                    std::vector<u64>(_slots.size())};

  for (std::size_t end = cfg.rpo.size(); end > 0; --end) {
    const std::size_t number = end - 1;
    const Block &block = *cfg.rpo[number];
    walk.read_live_out(block, number);
    walk.walk_block(block, number);
    walk.extend_live_in(block, number);
  }
  for (const DeadStoreCandidate &candidate : walk.candidates)
    if (!pepp::core::contains(_slots[candidate.slot].live_range, candidate.position))
      _dead_stores.push_back(candidate.site);
}

} // namespace pepp::tc::ssa
