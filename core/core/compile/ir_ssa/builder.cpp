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
#include <stdexcept>

namespace pepp::tc::ssa {

Block *Builder::new_block(bts::StringID name) {
  auto *block = _fn.arena.make<Block>();
  block->name = name;
  return block;
}

Ref Builder::append_block_param(Block *block, ValueClass cls, bts::StringID name) {
  const Ref param = _fn.new_tmp(cls, name);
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
  const Ref slot = _fn.new_tmp(pointer, name);
  const Ref bytes = _fn.get_con({static_cast<i64>(size)});
  return Ins{Operation::alloc(alignment), pointer, slot, {bytes}};
}

void Builder::set_current_location(const support::SourceLocation &location) {
  // Consecutive instructions often share a location.
  if (location == _fn.locations[_current_location.value]) return;
  _current_location = _fn.get_location(location);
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
  const Ref result = _fn.new_tmp(cls);
  place(Ins{op, cls, result, args});
  return result;
}

void Builder::place_blit(u32 size, Ref source, Ref destination) {
  place({Operation::blit(size), ValueClass::None, {}, {source, destination}});
}

Ref Builder::place_offset_address(ValueClass pointer, Ref base, i64 offset) {
  if (offset == 0) return base;
  return place(Op::Add, pointer, {base, _fn.get_con(Con{offset})});
}

void Builder::place_jump(const Jump &jump) {
  if (!_current) throw std::logic_error("place_jump: no current block");
  _current->jump = jump;
  _current = nullptr;
}

} // namespace pepp::tc::ssa
