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
#pragma once

#include <optional>
#include <span>
#include <vector>
#include "core/compile/ir_ssa/analysis/alias.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/loops.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/integers.h"
#include "core/math/geom/interval.hpp"

namespace pepp::tc::ssa {

// An Alloc in the start block of a constant size from 1 to 64 bytes, unescaped and without volatile access.
struct StackSlot {
  // The result of the Alloc.
  TmpID alloc;
  // In bytes.
  u32 size = 0;
  // The smallest interval containing every position where a byte of the slot is live. Only bytes written by a store
  // or blit are ever live. Empty if nothing reads such a byte.
  pepp::core::Interval<u32> live_range{};
};

// Returns the start block's unescaped allocs of constant size without volatile access, in instruction order.
// Changing the start block's instructions invalidates the pointers.
std::vector<const Ins *> find_unescaped_allocs(const Function &fn, const BaseOffsets &offsets,
                                               const AliasAnalysis &aliases);

// A byte offset from the start of a stack slot.
struct SlotOffset {
  // An index into StackLifetime::slots().
  u32 slot;
  i64 offset;
};

// The lifetimes of a function's stack slots, after LLVM's StackLifetime. Each instruction and jump of a reachable block
// has a read position and then a write position, numbered in reverse postorder of the blocks. Changing instructions or
// a jump, or adding or removing a block, invalidates the lifetimes.
class StackLifetime {
public:
  // Callers must pass a function in SSA form, analyses built from its current state, and loops built from the passed
  // graph. The offsets must outlive this StackLifetime.
  StackLifetime(const Function &fn, const ControlFlowGraph &cfg, const LoopInfo &loops, const BaseOffsets &offsets,
                const AliasAnalysis &aliases);

  // Returns the slots in the order of their allocs.
  std::span<const StackSlot> slots() const { return _slots; }
  // Returns the dead stores, i.e., each store and blit writing a slot outside the slot's live range.
  std::span<const InsSite> dead_stores() const { return _dead_stores; }
  // Returns nullopt unless the address is based on a slot.
  std::optional<SlotOffset> find_slot(Ref address) const;

private:
  const BaseOffsets &_offsets;
  std::vector<StackSlot> _slots;
  // Indexed by TmpID. For the result of a slot's Alloc, the index of the slot. Otherwise nullopt.
  std::vector<std::optional<u32>> _slot_indices;
  std::vector<InsSite> _dead_stores;
};

} // namespace pepp::tc::ssa
