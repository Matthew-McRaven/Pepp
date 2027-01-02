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
#pragma once

#include <array>
#include <utility>
#include "core/compile/ir_tac/function.hpp"

namespace pepp::tc::tac {

class Builder {
public:
  explicit Builder(Function &fn) : _fn(fn) {}

  // Appends a new temporary to the block's parameters and returns its Ref. The block may already have a terminator.
  Ref append_block_param(Block *block, ValueClass cls, bts::StringID name = {});
  // Appends an existing temporary to the block's parameters (e.g., one used before its definition).
  void append_block_param(Block *block, Ref param);
  // The index is into Terminator::successors. Throws std::logic_error if the terminator has no successor there.
  void append_argument(Block *block, std::size_t successor_index, Ref arg);
  void append_case(Block *block, i64 value, Block *target);
  void set_default_target(Block *block, Block *target);
  // Replaces the placeholder class of a temporary used before its definition.
  void set_tmp_class(Ref tmp, ValueClass cls);
  // Returns the Function::cons entry at the index of a Con Ref. The Ref must be a Con of this function.
  const Con &con_of(Ref con) const { return _fn.cons[con.index]; }
  // Returns an alloc for the caller to insert into the entry block. Throws std::logic_error if the alignment
  // is not a power of two.
  Ins new_alloc(ValueClass pointer, u64 size, u32 alignment, bts::StringID name = {});

  // Adds the location to Function::locations if new. A default DebugLocation clears the current location.
  void set_current_location(const support::DebugLocation &location);
  void set_current_location(SourceLocationID location) noexcept { _current_location = location; }
  SourceLocationID current_location() const noexcept { return _current_location; }
  // The first call for a block appends it to Function::blocks and sets its id. The first block appended is the entry
  // block. Throws std::logic_error if the block is null.
  void switch_to_block(Block *block);
  // Returns the block receiving instructions, or null before the first switch_to_block() and after set_terminator().
  Block *current() const noexcept { return _current; }
  // Appends an instruction writing a new temporary, and returns the temporary. Throws std::logic_error if no block is
  // current.
  Ref append_instruction(Operation op, ValueClass cls, std::array<Ref, 2> args = {});
  // Gives the instruction the current location if it has none. Throws std::logic_error if no block is current.
  void append_instruction(const Ins &ins);
  void append_store(DataType type, Ref value, Ref address, MemFlags flags = {});
  // Throws std::logic_error if no block is current or the size exceeds Operation::max_size.
  void append_blit(const ObjectLayout &layout, Ref source, Ref destination);
  // Returns the address a number of bytes past another. Appends an add only if that number is nonzero.
  Ref append_offset_address(ValueClass pointer, Ref base, i64 offset);
  // Ends the current block with the terminator, giving it the current location if it has none.
  void set_terminator(const Terminator &terminator);
  void set_jump(Block *target, std::vector<Ref> args = {});

private:
  Function &_fn;
  Block *_current = nullptr;
  SourceLocationID _current_location;
};

// Empties one block at a time. The callback must append each removed instruction it keeps. An appended instruction
// inherits the removed one's location unless it has its own.
template <typename F> void rewrite_instructions(Function &fn, Builder &builder, F &&f) {
  for (Block *block : fn.blocks) {
    const std::vector<Ins> old = std::exchange(block->ins, {});
    builder.switch_to_block(block);
    for (Ins ins : old) {
      builder.set_current_location(ins.location());
      f(ins);
    }
  }
}

} // namespace pepp::tc::tac
