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

#include "core/compile/ir_ssa/builder.hpp"
#include <algorithm>
#include <functional>
#include <stdexcept>

namespace pepp::tc::ssa {

namespace {
// Returns true if the constants match in type and value. Compares floats and doubles by their bits, so -0.0 differs
// from 0.0.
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

Block *Builder::new_block(bts::StringID name) {
  auto *block = _fn.arena.make<Block>();
  block->name = name;
  return block;
}

Ref Builder::new_tmp(ValueClass cls, bts::StringID name) {
  _fn.tmps.push_back({name, cls});
  return Ref::tmp(TmpID{static_cast<u32>(_fn.tmps.size() - 1)});
}

Ref Builder::get_con(const Con &con) {
  return Ref::con(ConID{find_or_add(_fn.cons, con, same_con)});
}

Ref Builder::append_block_param(Block *block, ValueClass cls, bts::StringID name) {
  const Ref param = new_tmp(cls, name);
  append_block_param(block, param);
  return param;
}

void Builder::append_block_param(Block *block, Ref param) { block->params.push_back(param.tmp_id()); }

void Builder::append_argument(Block *block, std::size_t target, Ref arg) {
  if (target >= block->jump.successors().size()) throw std::logic_error("append_argument: the jump has no such target");
  block->jump.targets[target].args.push_back(arg);
}

void Builder::set_tmp_class(Ref tmp, ValueClass cls) { _fn.tmps[tmp.index].cls = cls; }

Ref Builder::new_call_site(const CallSite &site) {
  CallSite &added = _fn.calls.emplace_back(site);
  added.args = _fn.arena.copy_array<Ref>(added.args);
  added.signature.params = _fn.arena.copy_array<AbiParam>(added.signature.params);
  return Ref::call(CallID{static_cast<u32>(_fn.calls.size() - 1)});
}

Ins Builder::new_alloc(ValueClass pointer, u64 size, u32 alignment, bts::StringID name) {
  const Ref slot = new_tmp(pointer, name);
  const Ref bytes = get_con({static_cast<i64>(size)});
  return Ins{Operation::alloc(alignment), pointer, slot, {bytes}};
}

void Builder::set_current_location(const support::SourceLocation &location) {
  // Consecutive instructions often share a location.
  if (location == _fn.locations[_current_location.value]) return;
  _current_location = SourceLocationID{find_or_add(_fn.locations, location)};
}

void Builder::switch_to_block(Block *block) {
  if (!block) throw std::logic_error("switch_to_block: null block");
  if (!_fn.is_valid(block)) {
    block->id = static_cast<u32>(_fn.blocks.size());
    _fn.blocks.push_back(block);
  }
  _current = block;
}

void Builder::place(const Ins &ins) {
  if (!_current) throw std::logic_error("place: no current block");
  Ins &placed = _current->ins.emplace_back(ins);
  if (!placed.location()) placed.set_location(_current_location);
}

Ref Builder::place(Operation op, ValueClass cls, std::array<Ref, 2> args) {
  const Ref result = new_tmp(cls);
  place(Ins{op, cls, result, args});
  return result;
}

void Builder::place_blit(u32 size, Ref source, Ref destination) {
  // A blit has no result, so its class is I16, the only class its OpInfo allows.
  place({Operation::blit(size), ValueClass::I16, {}, {source, destination}});
}

Ref Builder::place_offset_address(ValueClass pointer, Ref base, i64 offset) {
  if (offset == 0) return base;
  return place(Op::Add, pointer, {base, get_con(Con{offset})});
}

void Builder::place_jump(const Jump &jump) {
  if (!_current) throw std::logic_error("place_jump: no current block");
  _current->jump = jump;
  _current = nullptr;
}

} // namespace pepp::tc::ssa
