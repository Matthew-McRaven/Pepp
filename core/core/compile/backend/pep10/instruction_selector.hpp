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

#include <functional>
#include <span>
#include <vector>
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/instruction_liveness.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// The data that instruction selection reads for one TAC function. Callers must build every member from the function's
// current state.
struct FunctionLoweringInfo {
  const ssa::Function &fn;
  const ssa::Module &module;
  // Selection reads only the size, so a trial may pass a provisional frame.
  const FrameLayout &frame;
  // The labels that create_slot_labels() returns, indexed by TmpID. A null label marks a temporary without memory.
  std::span<core::symbol::Entry *const> labels;
  const ssa::UseDefLists &use_defs;
  const ssa::BaseOffsets &base_offsets;
  const ssa::InstructionLiveness &liveness;
};

// The location of a value. Operands in s, sf, sx and sfx modes count from SP after the prologue.
struct ValueLocation {
  // Null unless the value is in a register.
  ralloc::RegisterID reg;
  pep::AddrMode mode = pep::AddrMode::INVALID;
  Operand operand = {};
  // True if the value is the stack address itself, not the word stored there.
  bool is_slot_address = false;
};

// A selector of Pep/10 instructions for one TAC function.
class InstructionSelector {
public:
  // Callers must pass a function in TAC form and a streamer on a context given to define_symbols().
  InstructionSelector(const FunctionLoweringInfo &info, Streamer<PepInstruction> &streamer);

  // Places the function's label and code. Callers must pass one register per TmpID. Throws std::runtime_error for a
  // non-default section or an unsupported instruction, jump or operand.
  void select_function(std::span<const ralloc::RegisterID> registers);
  // Returns the code size of an instruction or jump, and rolls the code back. Throws as select_function() does.
  u32 size_in_bytes(ssa::InsSite site, std::span<const ralloc::RegisterID> registers);
  // Like size_in_bytes(), but for the prologue, which reserves the frame and moves each parameter.
  u32 prologue_size_in_bytes(std::span<const ralloc::RegisterID> registers);

private:
  // A register to compute in.
  struct ScratchRegister {
    ralloc::RegisterID reg;
    // True if the caller must pop the register afterward.
    bool pushed = false;
  };

  // Returns the size of the code that a callback places, then rolls back the lines and rewinds the local label index.
  u32 trial_size_in_bytes(std::span<const ralloc::RegisterID> registers, const std::function<void()> &place_code);
  // Reserves the frame, then copies each incoming argument to its parameter's register or slot.
  void place_prologue();
  // Places the code of an instruction or jump.
  void select(ssa::InsSite site);
  // Places a jump's code, omitting any BR to the block that follows in layout order.
  void select(const ssa::Jump &jump, ssa::InsSite site);
  // Branches through a table of target addresses, indexed by the value. Preserves the registers live after the site.
  // Throws std::runtime_error for a wide value or a switch without cases.
  void select_switch(const ssa::Jump &jump, ssa::InsSite site);
  // Loads the value into X and branches to the label if it is outside the range of the cases. Otherwise leaves in X the
  // byte offset of the value's table entry. Callers must pass the lowest case value and the number of values in the
  // range.
  void place_jump_table_header(ssa::Ref value, i16 low, u32 size, core::symbol::Entry *outside);
  // Places the label, then one address for each value in the range. A value without a case gets the default's address.
  void place_jump_table(const ssa::Jump &jump, core::symbol::Entry *table, i16 low, u32 size);
  // Compares two operands of one integer class and returns the predicate to test on the flags, which may differ from
  // the predicate passed. Pops any register that it pushes. Throws std::runtime_error for a wide address operand.
  ssa::Predicate select_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left, ssa::Ref right,
                                   ssa::InsSite site);
  // Like select_comparison(), but only for i32 or i64 operands, which it compares a word at a time.
  ssa::Predicate select_wide_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left, ssa::Ref right,
                                        ssa::InsSite site);
  // Pops any register pushed by a comparison, after moving a result in N or Z to C. Returns the predicate to test
  // afterward.
  ssa::Predicate pop_after_comparison(ssa::Predicate predicate, const ScratchRegister &work);
  // Moves the predicate's result from the flags into C, overwriting A, and returns uge (true if C is set) or ult (true
  // if C is clear). If the predicate is already uge or ult, returns it and places nothing.
  ssa::Predicate place_flags_to_carry(ssa::Predicate predicate);
  // Computes the instruction's result in one register, reading the right operand from memory or as an immediate.
  void select_arithmetic(const ssa::Ins &ins, ssa::InsSite site);
  // Computes an i32 or i64 result a word at a time from word 0, preserving the registers live after the site. Throws
  // std::runtime_error for an address operand.
  void select_wide_arithmetic(const ssa::Ins &ins, ssa::InsSite site);
  // Adds the two words and the carry in C, for a word above word 0. Unless it is the last word, leaves the carry out in
  // C.
  void place_add_with_carry(ralloc::RegisterID work, const ValueLocation &left, const ValueLocation &right,
                            bool is_last);
  // Subtracts the right word, and 1 more if C is clear, from the left word, for a word above word 0. Unless it is the
  // last word, leaves C clear after a borrow and set otherwise.
  void place_sub_with_borrow(ralloc::RegisterID work, const ValueLocation &left, const ValueLocation &right,
                             bool is_last);
  // Loads a byte or word, and extends it to the class of the result.
  void select_load(const ssa::Ins &ins, ssa::InsSite site);
  // Sets the result to 1 if the comparison holds, and to 0 otherwise.
  void select_cmp(const ssa::Ins &ins, ssa::InsSite site);
  void select_store(const ssa::Ins &ins, ssa::InsSite site);
  // Loads or stores more than a word, preserving the registers live after the site. Throws std::runtime_error for a
  // float constant.
  void select_wide_access(const ssa::Ins &ins, ssa::InsSite site);
  // Copies each word of a load or store, overwriting the register. Callers must pass the first byte's memory operand.
  void place_word_moves(const ssa::Ins &ins, ralloc::RegisterID work, const ValueLocation &memory);
  // Copies each word of a wide value to memory, overwriting the register. Callers must pass the memory operand of the
  // value's first byte.
  void place_word_stores(ssa::Ref value, u32 size, const ValueLocation &memory, ralloc::RegisterID work);
  // Copies a value wider than a word, preserving the registers live after the site. For a trunc, copies only the low
  // words of the operand that fit the result. Throws std::runtime_error for a float constant.
  void select_wide_copy(const ssa::Ins &ins, ssa::InsSite site);
  // Extends an integer of 8, 16 or 32 bits to the class of the result by the signedness of the data type. Preserves the
  // registers live after the site.
  void select_ext(const ssa::Ins &ins, ssa::InsSite site);
  // Shifts an integer by a constant count. If the count is negative or at least the integer's width, places nothing.
  // Preserves the registers live after the site. Throws std::runtime_error for a variable count.
  void select_shift(const ssa::Ins &ins, ssa::InsSite site);
  // Shifts a wide value into the result's slot, a word at a time. Preserves the registers live after the site. Callers
  // must pass a count below the width.
  void select_wide_shift(const ssa::Ins &ins, ssa::InsSite site, u32 count);
  // Loads a word from memory or an immediate into the register and shifts it as shl, shr or sar does. Callers must pass
  // a count from 0 to 15.
  void place_shifted_word(ssa::Op op, const ValueLocation &from, ralloc::RegisterID reg, u32 count);
  // Shifts two adjacent words of a wide value together in A and X. Returns the register holding the result word, which
  // is the high word of the two for shl and the low word for shr and sar. Up to a count of 8, the other register holds
  // the remaining word of the shifted pair. For shr, callers must clear the copies of the sign in it. Overwrites A and
  // X. Callers must pass a count from 1 to 15 and the index of the lower word.
  ralloc::RegisterID place_pair_shift(ssa::Op op, ssa::Ref value, u32 low_word, u32 count);
  // Shifts the register as shl, shr or sar does. Callers must pass a count from 1 to 15.
  void place_shift(ssa::Op op, ralloc::RegisterID reg, u32 count);
  // Sign-extends the low byte of the register. Callers must clear its high byte first.
  void place_sign_extension(ralloc::RegisterID reg);
  // Sets every bit of the register to its sign bit.
  void place_sign_copies(ralloc::RegisterID reg);
  // Stores the high words of an extension's result, starting at a given word. Stores copies of the sign bit for a
  // signed data type, and 0 otherwise. Overwrites the register. Callers must load the word below the given one into the
  // register.
  void place_high_words(const ssa::Ins &ins, ralloc::RegisterID work, u32 first_word);
  // Copies a record or array by pieces or in a loop, chosen by its size and by whether both addresses are known. Passes
  // must leave every blit whole, so that we can later also call a runtime helper from here.
  void select_blit(const ssa::Ins &ins, ssa::InsSite site);
  // Calls a function at a symbol or integer address, or through a pointer in a register or slot. Preserves the
  // registers live after the site. The callee stores an aggregate or 8-byte result in the memory of the call's
  // temporary, or above the arguments if nothing reads it.
  void select_call(const ssa::Ins &ins, ssa::InsSite site);
  // Copies a byval argument to a stack offset. Overwrites A and X. Callers must reserve the bytes there and, if a
  // register holds the argument's address, store it there first.
  void place_byval_copy(ssa::Ref argument, u32 size, u32 stack_offset);
  // Copies a record or array a word at a time through a register, then any last odd byte. Callers must pass known
  // addresses.
  void place_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size,
                            ralloc::RegisterID work);
  // Copies a record or array from its end, indexing both addresses by X. Loops only over two or more words. Overwrites
  // A and X. Callers must pass addresses that are known or stored on the stack.
  void place_copy_loop(const ValueLocation &source, const ValueLocation &destination, u32 size);
  // Copies the returned record or array to the memory at the caller's hidden pointer. Overwrites A and X. Callers must
  // not hold a live value in either.
  void place_result_copy(ssa::Ref address);
  // Returns the location of the hidden result pointer in the caller's arguments.
  ValueLocation hidden_pointer_location() const;
  // Copies the returned scalar, record or array to where the caller expects it. Overwrites A and X. Callers must not
  // hold a live value in either.
  void place_return_value(ssa::Ref value);
  // Computes in A the address of a stack location.
  void place_stack_address(const ValueLocation &location);
  // Copies a byte or word between two locations, overwriting the register.
  void place_move(ralloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to, u8 bytes);

  // Returns an immediate 0 for undef.
  ValueLocation location_of(ssa::Ref ref) const;
  ValueLocation location_of(const ssa::BaseOffset &value) const;
  // Returns the location of a wide value's word, counting from 0 at the least significant. Throws std::runtime_error
  // for an address or a float constant, and std::logic_error for a temporary with a register.
  ValueLocation word_location(ssa::Ref ref, u32 word) const;
  // Places an instruction whose operand is one word of a value. Throws as word_location() does.
  void place_word(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, ssa::Ref ref, u32 word);
  // Returns the stack location a number of bytes into the temporary's slot.
  ValueLocation slot_location(ssa::TmpID tmp, i64 offset = 0) const;
  // Returns the stack location a number of bytes above the current SP.
  ValueLocation stack_location(u32 offset = 0) const;
  // Returns the word just pushed for a value in a register, and otherwise the location. Callers must push A before X.
  ValueLocation saved_location(const ValueLocation &location, bool x_pushed) const;
  // Returns an immediate location for the symbol's address plus a byte offset.
  ValueLocation symbol_location(bts::StringID name, i64 offset) const;
  // Returns the result's register if it has one. Otherwise, reuses the register of an operand dying at the site, or
  // scavenges one. Callers must pop a pushed register.
  ScratchRegister work_register(const ssa::Ins &ins, ssa::InsSite site);
  // Returns the first of A and X for which is_register_used() is false. If there is none, pushes A and returns it.
  // Callers must pop a pushed register.
  ScratchRegister scavenge_register(ssa::InsSite site);
  // Returns true if the register holds a value live after the site. Ignores the result of the instruction there.
  bool is_register_used(ralloc::RegisterID reg, ssa::InsSite site) const;
  bool is_read(ssa::TmpID tmp) const;
  // Returns the value's register if it has one, and otherwise scavenges one, since STWr and CPWr read a register.
  // Callers must load the value into it and pop a pushed register.
  ScratchRegister register_for_value(ssa::Ref ref, ssa::InsSite site);

  void load(ssa::Ref ref, ralloc::RegisterID reg);
  // Loads the low byte of a value and clears the high byte of the register. Callers must pass a value of at most a
  // word.
  void load_low_byte(ssa::Ref ref, ralloc::RegisterID reg);
  // Preserves the registers live after the site.
  void store(ssa::Ref ref, ssa::TmpID to, ssa::InsSite site);
  void store_to_slot(ralloc::RegisterID reg, ssa::TmpID tmp);
  void copy_register(ralloc::RegisterID from, ralloc::RegisterID to);
  void push(ralloc::RegisterID reg);
  void pop(ralloc::RegisterID reg);
  void drop_word();
  // Pops a register if it holds a value live after the site, and otherwise drops its stack word. Callers must restore
  // registers in reverse order of their pushes.
  void restore(ralloc::RegisterID reg, ssa::InsSite site);
  // Moves SP down and adds the bytes to _pushed. Places nothing for 0.
  void reserve_bytes(u32 bytes);
  // Moves SP up over bytes reserved by reserve_bytes() or push().
  void drop_bytes(u32 bytes);
  // Branches to the true target if the flags satisfy the predicate, and otherwise to the false target. Pass the block
  // that follows in layout order, or null after the last one.
  void place_branches(ssa::Predicate predicate, const ssa::Block &if_true, const ssa::Block &if_false,
                      const ssa::Block *next);
  // Places a BR to the target unless it is the next block.
  void place_jump(const ssa::Block &target, const ssa::Block *next);
  void place_branch(pep::SharedOpBehavior behavior, const ssa::Block &target);
  void place_branch(pep::SharedOpBehavior behavior, core::symbol::Entry *label);
  // Returns the next unused label for a branch inside the code of one IL instruction.
  core::symbol::Entry *next_local_label();
  // Callers must count an s, sf, sx or sfx operand from SP after the prologue.
  void place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, pep::AddrMode mode = pep::AddrMode::Unary,
             Operand operand = {});
  void place(pep::SharedOpBehavior behavior, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});
  // Places an instruction whose operand is an immediate or in memory. Callers must not pass a slot address.
  void place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, const ValueLocation &location);
  void place(pep::SharedOpBehavior behavior, const ValueLocation &location);

  FunctionLoweringInfo _info;
  Streamer<PepInstruction> &_streamer;
  // Indexed by TmpID. Valid only during the public call that passed the span.
  std::span<const ralloc::RegisterID> _registers;
  // Indexed by Block::id. Null for the start block.
  std::vector<core::symbol::Entry *> _block_labels;
  // Labels for branches inside the code of one IL instruction.
  std::vector<core::symbol::Entry *> _local_labels;
  // Indexes _local_labels. A rollback keeps a trial's symbols, so trial_size_in_bytes() rewinds the index to reuse
  // them.
  std::size_t _next_local_label = 0;
  // The count of bytes reserved below the frame by reserve_bytes().
  u32 _pushed = 0;
};

} // namespace pepp::tc::backend::pep10
