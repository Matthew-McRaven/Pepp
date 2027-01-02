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
 */

#include "core/compile/ir_tac/function.hpp"
#include <algorithm>
#include <functional>

namespace pepp::tc::tac {

namespace {
// Compares floats and doubles by their bits, so -0.0 differs from 0.0.
bool same_con(const Con &lhs, const Con &rhs) {
  if (lhs.value.index() != rhs.value.index()) return false;
  else if (const auto bits = float_bits(lhs)) return bits == float_bits(rhs);
  return lhs.value == rhs.value;
}

// Returns the index of an entry equal to the value, appending the value if there is none.
template <typename T, typename Equal = std::ranges::equal_to>
u32 find_or_add(std::vector<T> &entries, const T &value, Equal equal = {}) {
  auto it = std::ranges::find_if(entries, [&](const T &entry) { return equal(value, entry); });
  if (it == entries.end()) it = entries.insert(it, value);
  return static_cast<u32>(it - entries.begin());
}
} // namespace

Block *Function::new_block(bts::StringID name) {
  auto *block = arena.make<Block>();
  block->name = name;
  return block;
}

Ref Function::new_tmp(ValueClass cls, bts::StringID name) {
  tmps.push_back({name, cls});
  return Ref::tmp(TmpID{static_cast<u32>(tmps.size() - 1)});
}

Ref Function::get_con(const Con &con) { return Ref::con(ConID{find_or_add(cons, con, same_con)}); }

Ref Function::new_call_site(const CallSite &site) {
  CallSite &added = calls.emplace_back(site);
  added.args = arena.copy_array<Ref>(added.args);
  added.signature.params = arena.copy_array<AbiParam>(added.signature.params);
  return Ref::call(CallID{static_cast<u32>(calls.size() - 1)});
}

Ref Function::new_stack_slot(const StackSlot &slot) {
  stack_slots.push_back(slot);
  return Ref::slot(SlotID{static_cast<u32>(stack_slots.size() - 1)});
}

Ref Function::new_memory_operand(Ref base, i64 offset) {
  if (offset == 0) return base;
  mems.push_back({base, offset});
  return Ref::mem(MemID{static_cast<u32>(mems.size() - 1)});
}

SourceLocationID Function::get_location(const support::DebugLocation &location) {
  const auto [entry, inserted] =
      location_ids.try_emplace(location, SourceLocationID{static_cast<u32>(locations.size())});
  if (inserted) locations.push_back(location);
  return entry->second;
}

} // namespace pepp::tc::tac
