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

#include "core/compile/ir_tac/builder.hpp"
#include <stdexcept>

namespace pepp::tc::tac {

Ref Builder::append_block_param(Block *block, ValueClass cls, bts::StringID name) {
  const Ref param = _fn.new_tmp(cls, name);
  append_block_param(block, param);
  return param;
}

void Builder::append_block_param(Block *block, Ref param) { block->params.push_back(param.tmp_id()); }

void Builder::append_argument(Block *block, std::size_t successor_index, Ref arg) {
  if (successor_index >= block->terminator.successors.size())
    throw std::logic_error("append_argument: the terminator has no such successor");
  block->terminator.successors[successor_index].args.push_back(arg);
}

void Builder::append_case(Block *block, i64 value, Block *target) {
  Terminator &terminator = block->terminator;
  if (terminator.op != TerminatorOp::Switch) throw std::logic_error("append_case: the block does not end in a switch");
  terminator.case_values.push_back(value);
  terminator.successors.push_back(BlockCall{target});
}

void Builder::set_default_target(Block *block, Block *target) {
  if (block->terminator.op != TerminatorOp::Switch)
    throw std::logic_error("set_default_target: the block does not end in a switch");
  block->terminator.successors.at(0) = BlockCall{target};
}

void Builder::set_tmp_class(Ref tmp, ValueClass cls) { _fn.tmps[tmp.index].cls = cls; }

Ins Builder::new_alloc(ValueClass pointer, u64 size, u32 alignment, bts::StringID name) {
  const Ref slot = _fn.new_tmp(pointer, name);
  const Ref bytes = _fn.get_con({static_cast<i64>(size)});
  return Ins{Operation::alloc(alignment), pointer, slot, {bytes}};
}

void Builder::set_current_location(const support::DebugLocation &location) {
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

void Builder::append_instruction(const Ins &ins) {
  if (!_current) throw std::logic_error("append_instruction: no current block");
  Ins &appended = _current->ins.emplace_back(ins);
  if (!appended.location()) appended.set_location(_current_location);
}

Ref Builder::append_instruction(Operation op, ValueClass cls, std::array<Ref, 2> args) {
  const Ref result = _fn.new_tmp(cls);
  append_instruction(Ins{op, cls, result, args});
  return result;
}

void Builder::append_store(DataType type, Ref value, Ref address, MemFlags flags) {
  append_instruction({Operation::memory(Opcode::Store, type, flags), ValueClass::None, {}, {value, address}});
}

void Builder::append_blit(const ObjectLayout &layout, Ref source, Ref destination) {
  const auto operation = Operation::blit(static_cast<u32>(layout.size), layout.align);
  append_instruction({operation, ValueClass::None, {}, {source, destination}});
}

Ref Builder::append_offset_address(ValueClass pointer, Ref base, i64 offset) {
  if (offset == 0) return base;
  return append_instruction(Opcode::Add, pointer, {base, _fn.get_con(Con{offset})});
}

void Builder::set_terminator(const Terminator &terminator) {
  if (!_current) throw std::logic_error("set_terminator: no current block");
  _current->terminator = terminator;
  if (!terminator.location) _current->terminator.location = _current_location;
  _current = nullptr;
}

void Builder::set_jump(Block *target, std::vector<Ref> args) {
  set_terminator({TerminatorOp::Jump, {}, {BlockCall{target, std::move(args)}}});
}

} // namespace pepp::tc::tac
