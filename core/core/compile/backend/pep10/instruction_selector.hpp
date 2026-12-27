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

#include <optional>
#include <span>
#include <vector>
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/backend/pep10/function_lowering_info.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Operands in s, sf, sx and sfx modes count from SP after the prologue.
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
  // Callers must pass a streamer on a define_symbols() context. Arguments must outlive the selector.
  InstructionSelector(const FunctionLoweringInfo &info, const FrameLayout &frame,
                      std::span<core::symbol::Entry *const> labels, Streamer<PepInstruction> &streamer);

  // Places the function's label and code. Callers must pass one register per TmpID. Throws std::runtime_error for a
  // non-default section or an unsupported instruction, jump or operand.
  void select_function(std::span<const ralloc::RegisterID> registers);
  // Returns the maximum size of the instruction's or jump's code, and places nothing. Throws as select_function() does.
  u32 size_in_bytes(ssa::ProgramPoint point, std::span<const ralloc::RegisterID> registers);
  u32 prologue_size_in_bytes(std::span<const ralloc::RegisterID> registers);

private:
  struct ScratchRegister {
    ralloc::RegisterID reg;
    // True if the caller must pop the register afterward.
    bool pushed = false;
  };

  // Runs the callback in a dry run, and returns the size of its code.
  u32 dry_run_size_in_bytes(std::span<const ralloc::RegisterID> registers, const auto &place_code);
  // Reserves the frame and moves each argument to its parameter's register or slot.
  void place_prologue();
  // Places the code of an instruction or jump. Like each select_*() below, preserves the registers live after it.
  void select(ssa::ProgramPoint point);
  // Omits any BR to the block placed next.
  void select(const ssa::Jump &jump, ssa::ProgramPoint point);
  // Branches through a table of target addresses, indexed by the value.
  void select_switch(const ssa::Jump &jump, ssa::ProgramPoint point);
  // Leaves in X the byte offset of the value's table entry, or branches to the label for a value outside the cases'
  // range. Callers must pass the range's lowest value and its size.
  void place_jump_table_header(ssa::Ref value, i16 low, u32 size, core::symbol::Entry *outside);
  // A value in the range without a case gets the default's address.
  void place_jump_table(const ssa::Jump &jump, core::symbol::Entry *table, i16 low, u32 size);
  // Returns the predicate to test, which may differ from the one passed. Callers must pass an integer class.
  ssa::Predicate select_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left, ssa::Ref right,
                                   ssa::ProgramPoint point);
  // Like select_comparison(), but only for i32 or i64 operands.
  ssa::Predicate select_wide_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left, ssa::Ref right,
                                        ssa::ProgramPoint point);
  // Pops any pushed register, first moving a result in N or Z to C. Returns the predicate to test afterward.
  ssa::Predicate pop_after_comparison(ssa::Predicate predicate, const ScratchRegister &work);
  // Moves the predicate's result into C, overwriting A, and returns uge (true if C is set) or ult (true if C is clear).
  // Places nothing for uge or ult.
  ssa::Predicate place_flags_to_carry(ssa::Predicate predicate);
  void select_arithmetic(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Computes an i32 or i64 result a word at a time from word 0.
  void select_wide_arithmetic(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Adds two words and C, for a word above word 0. Leaves the carry out in C, except for the last word.
  void place_add_with_carry(ralloc::RegisterID work, const ValueLocation &left, const ValueLocation &right,
                            bool is_last);
  // Like place_add_with_carry(), but subtracts. A clear C is a borrow, both in and out.
  void place_sub_with_borrow(ralloc::RegisterID work, const ValueLocation &left, const ValueLocation &right,
                             bool is_last);
  // Loads a byte or word, and extends it to the class of the result.
  void select_load(const ssa::Ins &ins, ssa::ProgramPoint point);
  void select_cmp(const ssa::Ins &ins, ssa::ProgramPoint point);
  void select_store(const ssa::Ins &ins, ssa::ProgramPoint point);
  void select_indexed_store(const ssa::Ins &ins, ssa::ProgramPoint point, const ValueLocation &memory);
  void select_wide_access(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Overwrites the register. Callers must pass the memory operand of the first byte.
  void place_word_moves(const ssa::Ins &ins, ralloc::RegisterID work, const ValueLocation &memory);
  // Overwrites the register. Callers must pass the memory operand of the first byte.
  void place_word_stores(ssa::Ref value, u32 size, const ValueLocation &memory, ralloc::RegisterID work);
  // For a trunc, copies only the low words that fit the result.
  void select_wide_copy(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Extends an integer of 8, 16 or 32 bits by the signedness of the data type.
  void select_ext(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Shifts by a constant count. Places nothing if the count is negative or at least the width.
  void select_shift(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Callers must pass a count below the width.
  void select_wide_shift(const ssa::Ins &ins, ssa::ProgramPoint point, u32 count);
  // Callers must pass shl, shr or sar, a count from 0 to 15, and a word in memory or in an immediate.
  void place_shifted_word(ssa::Op op, const ValueLocation &from, ralloc::RegisterID reg, u32 count);
  // Returns the register holding the shifted pair's high word for shl, and its low word for shr and sar. Up to a count
  // of 8, the other register holds the other word. For shr, callers must clear the sign copies in it. Overwrites A and
  // X. Callers must pass the lower word's index and a count from 1 to 15.
  ralloc::RegisterID place_pair_shift(ssa::Op op, ssa::Ref value, u32 low_word, u32 count);
  // Callers must pass shl, shr or sar, and a count from 1 to 15.
  void place_shift(ssa::Op op, ralloc::RegisterID reg, u32 count);
  // Sign-extends the low byte. Callers must clear the high byte first.
  void place_sign_extension(ralloc::RegisterID reg);
  // Sets every bit of the register to its sign bit.
  void place_sign_copies(ralloc::RegisterID reg);
  // Stores sign copies for a signed data type, and 0 otherwise, from the given word up. Overwrites the register.
  // Callers must load the word below the given one into the register.
  void place_high_words(const ssa::Ins &ins, ralloc::RegisterID work, u32 first_word);
  // Passes must leave every blit whole, so that we can later also call a runtime helper from here.
  void select_blit(const ssa::Ins &ins, ssa::ProgramPoint point);
  // An aggregate or 8-byte result goes to the memory of the call's temporary, or above the arguments if there is none.
  void select_call(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Overwrites A and X. Callers must reserve the bytes at the offset and, if a register holds the argument's address,
  // store it there first.
  void place_byval_copy(ssa::Ref argument, u32 size, u32 stack_offset);
  // Overwrites the register. Callers must pass known addresses.
  void place_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size,
                            ralloc::RegisterID work);
  // Copies from the end, overwriting A and X. Callers must pass addresses that are known or stored on the stack.
  void place_copy_loop(const ValueLocation &source, const ValueLocation &destination, u32 size);
  // Copies to the memory at the caller's hidden pointer. Overwrites A and X.
  void place_result_copy(ssa::Ref address);
  ValueLocation hidden_pointer_location() const;
  // Overwrites A and X.
  void place_return_value(ssa::Ref value);
  // Computes the location's address in A.
  void place_stack_address(const ValueLocation &location);
  // Copies a byte or word, overwriting the register.
  void place_move(ralloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to, u8 bytes);

  // Returns an immediate 0 for undef.
  ValueLocation location_of(ssa::Ref ref) const;
  ValueLocation location_of(const ssa::BaseOffset &value) const;
  // Returns nullopt if the temporary has a register or no equivalent memory.
  std::optional<ValueLocation> equivalent_memory_location(ssa::TmpID tmp) const;
  // Returns null unless the pointer holds only its index.
  const ssa::IndexedAddress *find_indexed_address(ssa::TmpID pointer) const;
  // Returns nullopt unless the pointer holds only its index. Callers must load the pointer into X before the access.
  std::optional<ValueLocation> indexed_location(ssa::Ref pointer) const;
  // Word 0 is the least significant. Throws std::logic_error for a temporary with a register.
  ValueLocation word_location(ssa::Ref ref, u32 word) const;
  void place_word(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, ssa::Ref ref, u32 word);
  // Returns the stack location a number of bytes into the temporary's slot.
  ValueLocation slot_location(ssa::TmpID tmp, i64 offset = 0) const;
  // Returns the stack location a number of bytes above the current SP.
  ValueLocation stack_location(u32 offset = 0) const;
  // Returns the word just pushed for a value in a register, and otherwise the location. Callers must push A before X.
  ValueLocation saved_location(const ValueLocation &location, bool x_pushed) const;
  // Returns an immediate location for the symbol's address plus a byte offset.
  ValueLocation symbol_location(bts::StringID name, i64 offset) const;
  // Returns the result's register, or else a dying operand's, or else a scavenged one.
  ScratchRegister work_register(const ssa::Ins &ins, ssa::ProgramPoint point);
  // Returns the first unused of A and X, or else pushes and returns A.
  ScratchRegister scavenge_register(ssa::ProgramPoint point);
  // Returns true if the register holds a value live after the instruction or jump. Ignores the instruction's result.
  bool is_register_used(ralloc::RegisterID reg, ssa::ProgramPoint point) const;
  bool is_read(ssa::TmpID tmp) const;
  // Returns false in a dry run, since the final frame may give the values two slots.
  bool shares_slot(ssa::Ref ref, ssa::TmpID tmp) const;
  // Returns the value's register, or else a scavenged one. Callers must load the value into the register.
  ScratchRegister register_for_value(ssa::Ref ref, ssa::ProgramPoint point);

  void load(ssa::Ref ref, ralloc::RegisterID reg);
  // Clears the register's high byte. Callers must pass a value of at most a word.
  void load_low_byte(ssa::Ref ref, ralloc::RegisterID reg);
  // Preserves the registers live after the instruction or jump.
  void copy(ssa::Ref from, ssa::TmpID to, ssa::ProgramPoint point);
  void store_to_slot(ralloc::RegisterID reg, ssa::TmpID tmp);
  void copy_register(ralloc::RegisterID from, ralloc::RegisterID to);
  void push(ralloc::RegisterID reg);
  void pop(ralloc::RegisterID reg);
  void drop_word();
  // Pops the register if live after the instruction or jump, or else drops its word. Callers must restore in reverse
  // order of pushes.
  void restore(ralloc::RegisterID reg, ssa::ProgramPoint point);
  // Adds the bytes to _pushed. Places nothing for 0.
  void reserve_bytes(u32 bytes);
  // Undoes reserve_bytes() or push().
  void drop_bytes(u32 bytes);
  // Callers must pass the block placed next, or null after the last one.
  void place_branches(ssa::Predicate predicate, const ssa::Block &if_true, const ssa::Block &if_false,
                      const ssa::Block *next);
  // Places nothing if the target is the next block.
  void place_jump(const ssa::Block &target, const ssa::Block *next);
  void place_branch(pep::SharedOpBehavior behavior, const ssa::Block &target);
  void place_branch(pep::SharedOpBehavior behavior, core::symbol::Entry *label);
  // Returns a label for branches within the code of one IL instruction, or null in a dry run.
  core::symbol::Entry *next_local_label();
  // Appends nothing in a dry run.
  void append_label(core::symbol::Entry *label);
  // Callers must count an s, sf, sx or sfx operand from SP after the prologue.
  void place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, pep::AddrMode mode = pep::AddrMode::Unary,
             Operand operand = {});
  void place(pep::SharedOpBehavior behavior, pep::AddrMode mode = pep::AddrMode::Unary, Operand operand = {});
  // Callers must pass an immediate or a memory location other than a slot address.
  void place(pep::SharedOpBehavior behavior, ralloc::RegisterID reg, const ValueLocation &location);
  void place(pep::SharedOpBehavior behavior, const ValueLocation &location);

  const FunctionLoweringInfo &_info;
  // A dry run reads only the frame's size. Callers must assign the final layout before select_function().
  const FrameLayout &_frame;
  // Indexed by TmpID. Set by create_slot_labels(), and null for a temporary without memory.
  std::span<core::symbol::Entry *const> _labels;
  Streamer<PepInstruction> &_streamer;
  // Indexed by TmpID. Valid only during the public call that passed the span.
  std::span<const ralloc::RegisterID> _registers;
  // Indexed by Block::id. Null for the start block.
  std::vector<core::symbol::Entry *> _block_labels;
  // Indexed by Block::id. The next block to place, or null after the last.
  std::vector<const ssa::Block *> _next_blocks;
  // Bytes reserved below the frame by reserve_bytes().
  u32 _pushed = 0;
  // True while selecting a volatile load or store.
  bool _is_volatile = false;
  // True while the selector only counts the bytes of code.
  bool _dry_run = false;
  u32 _dry_run_bytes = 0;
};

} // namespace pepp::tc::backend::pep10
