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

#include <vector>
#include "core/compile/ssa/function.hpp"

namespace pepp::tc::ssa {

// The construction state of a Function. place() queues an instruction, and place_jump() or idup() moves it into a
// block.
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
  // Appends the call site to Function::calls and returns its Ref, the second operand of a Call. Copies the arguments
  // and parameter types into the function's arena, so the caller may discard its arrays.
  Ref new_call_site(const CallSite &site);

  // Sets the location for later place() calls, like IRBuilder::SetCurrentDebugLocation in LLVM. Appends the location to
  // Function::locations only if no entry equals it. A default SourceLocation clears the current location.
  void set_current_location(const support::SourceLocation &location);
  // Gives the instruction the current location if it has none.
  void place(const Ins &ins);
  // Moves the placed instructions into the block, ends it with the jump, and appends it to Function::blocks. Call
  // place_jump() for blocks in layout order, the start block first.
  void place_jump(Block *block, const Jump &jump);
  // Replaces the instructions of a block that has a jump. Reverses the placed sequence first, so a pass that walks
  // backward can place the last instruction first.
  void idup(Block *block);

private:
  Function &_fn;
  std::vector<Ins> _ins;
  SourceLocationID _current_location;
};

} // namespace pepp::tc::ssa
