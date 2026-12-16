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

#include "core/compile/ssa/builder.hpp"
#include <algorithm>
#include <bit>
#include <functional>
#include <optional>

namespace pepp::tc::ssa {

namespace {
// Returns the bits of a floating-point constant. Otherwise returns nullopt.
std::optional<u64> float_bits(const Con &con) {
  if (const auto *single = std::get_if<float>(&con.value)) return std::bit_cast<u32>(*single);
  else if (const auto *wide = std::get_if<double>(&con.value)) return std::bit_cast<u64>(*wide);
  return std::nullopt;
}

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

void Builder::append_block_param(Block *block, Ref param) {
  std::vector<TmpID> params(block->params.begin(), block->params.end());
  params.push_back(param.tmp_id());
  block->params = _fn.arena.copy_array<TmpID>(params);
}

void Builder::set_tmp_class(Ref tmp, ValueClass cls) { _fn.tmps[tmp.index].cls = cls; }

Ref Builder::new_call_site(const CallSite &site) {
  CallSite &added = _fn.calls.emplace_back(site);
  added.args = _fn.arena.copy_array<Ref>(added.args);
  added.signature.params = _fn.arena.copy_array<AbiParam>(added.signature.params);
  return Ref::call(CallID{static_cast<u32>(_fn.calls.size() - 1)});
}

void Builder::set_current_location(const support::SourceLocation &location) {
  _current_location = SourceLocationID{find_or_add(_fn.locations, location)};
}

void Builder::place(const Ins &ins) {
  Ins &placed = _ins.emplace_back(ins);
  if (!placed.location()) placed.set_location(_current_location);
}

void Builder::place_jump(Block *block, const Jump &jump) {
  block->id = static_cast<u32>(_fn.blocks.size());
  block->ins = _fn.arena.copy_array<Ins>(_ins);
  block->jump = jump;
  for (BlockCall &target : block->jump.targets) target.args = _fn.arena.copy_array<Ref>(target.args);
  _fn.blocks.push_back(block);
  _ins.clear();
}

void Builder::idup(Block *block) {
  std::ranges::reverse(_ins);
  block->ins = _fn.arena.copy_array<Ins>(_ins);
  _ins.clear();
}

} // namespace pepp::tc::ssa
