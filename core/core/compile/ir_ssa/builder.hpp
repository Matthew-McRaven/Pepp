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
#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// The construction state of a Function. switch_to_block() selects the block receiving place() calls, and place_jump()
// ends that block.
class Builder {
public:
  explicit Builder(Function &fn) : _fn(fn) {}

  Block *new_block(bts::StringID name);
  Ref new_tmp(ValueClass cls, bts::StringID name = {});
  // Appends a new temporary to the block's parameters and returns its Ref. The block may already have a jump.
  Ref append_block_param(Block *block, ValueClass cls, bts::StringID name = {});
  // Appends an existing temporary to the block's parameters (e.g., one used before its definition).
  void append_block_param(Block *block, Ref param);
  // Appends an argument to the jump's successor at an index into Jump::successors(). Throws std::logic_error if the
  // jump has no successor at that index.
  void append_argument(Block *block, std::size_t target, Ref arg);
  // Replaces the placeholder class of a temporary used before its definition.
  void set_tmp_class(Ref tmp, ValueClass cls);
  // Returns a Ref to the constant, appending to Function::cons only if no entry equals it.
  Ref get_con(const Con &con);
  // Returns the Function::cons entry at the index of a Con Ref. The Ref must be a Con of this function.
  const Con &con_of(Ref con) const { return _fn.cons[con.index]; }
  // Appends the call site to Function::calls and returns its Ref, the second operand of a Call. Copies the arguments
  // and parameter types into the function's arena, so the caller may discard its arrays.
  Ref new_call_site(const CallSite &site);
  // Returns an unplaced alloc writing a new temporary, for the caller to insert into the start block. Throws
  // std::logic_error if the alignment is not a power of two.
  Ins new_alloc(ValueClass pointer, u64 size, u32 alignment, bts::StringID name = {});

  // Sets the location for later place() calls. Appends the location to Function::locations only if no entry equals it.
  // A default SourceLocation clears the current location.
  void set_current_location(const support::SourceLocation &location);
  // Makes the block current. On first entry, appends the block to Function::blocks and assigns its id, so layout follows
  // entry order and the first block entered is the start block. Throws std::logic_error if the block is null.
  void switch_to_block(Block *block);
  // Returns the block receiving instructions, or null before the first switch_to_block() and after place_jump().
  Block *current() const noexcept { return _current; }
  // Appends an instruction writing a new temporary of the given class, and returns the temporary. Throws
  // std::logic_error if no block is current.
  Ref place(Operation op, ValueClass cls, std::array<Ref, 2> args = {});
  // Appends the instruction to the current block, giving it the current location if it has none. Throws
  // std::logic_error if no block is current.
  void place(const Ins &ins);
  // Appends a blit of bytes from one address to another. Throws std::logic_error if no block is current or the blit is
  // larger than Operation::max_size.
  void place_blit(u32 size, Ref source, Ref destination);
  // Returns the address a number of bytes past another. Places an add only if that number is nonzero.
  Ref place_offset_address(ValueClass pointer, Ref base, i64 offset);
  // Ends the current block with the jump, leaving no block current. Throws std::logic_error if no block is current.
  void place_jump(const Jump &jump);

private:
  Function &_fn;
  Block *_current = nullptr;
  SourceLocationID _current_location;
};

// Empties one block at a time and passes f a copy of each removed instruction. f must place each copy it keeps.
// Each instruction placed by f inherits the removed one's location unless it has its own.
template <typename F> void rewrite_instructions(Function &fn, Builder &builder, F &&f) {
  for (Block *block : fn.blocks) {
    const std::vector<Ins> old = std::exchange(block->ins, {});
    builder.switch_to_block(block);
    for (Ins ins : old) {
      builder.set_current_location(fn.locations[ins.location().value]);
      f(ins);
    }
  }
}

} // namespace pepp::tc::ssa
