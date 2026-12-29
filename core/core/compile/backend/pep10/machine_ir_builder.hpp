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
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/compile/backend/pep10/virt_reg_map.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

inline pep::SharedOpBehavior load_behavior(u8 bytes) {
  return bytes == 1 ? pep::SharedOpBehavior::LDB : pep::SharedOpBehavior::LDW;
}

inline pep::SharedOpBehavior store_behavior(u8 bytes) {
  return bytes == 1 ? pep::SharedOpBehavior::STB : pep::SharedOpBehavior::STW;
}

// The code of one function, and the bytes pushed below its frame.
class MachineIRBuilder {
public:
  // The streamer must outlive the builder.
  MachineIRBuilder(const tac::Function &fn, asmb::Streamer<asmb_pep::Instruction> &streamer);

  asmb::Streamer<asmb_pep::Instruction> &streamer() { return _streamer; }
  asmb::Context &context() { return _streamer.context(); }

  // Returns the size of the code selected by the callback, and appends nothing.
  u32 dry_run_size_in_bytes(const auto &append_code) {
    _dry_run = true;
    _dry_run_bytes = 0;
    append_code();
    _dry_run = false;
    // An exception skips this reset, so codegen_module() can report the error's location.
    _streamer.set_current_location({});
    // Clear the flag left by a volatile access, since the prologue never sets it.
    _is_volatile = false;
    // The frame is not reserved until the prologue runs.
    _frame_size = 0;
    return _dry_run_bytes;
  }
  bool is_dry_run() const { return _dry_run; }
  // Applies to every instruction appended until the next call.
  void set_volatile(bool is_volatile) { _is_volatile = is_volatile; }

  // Callers must count an s, sf, sx or sfx operand from SP after the prologue.
  void append_instruction(pep::SharedOpBehavior behavior, regalloc::RegisterID reg,
                          pep::AddrMode mode = pep::AddrMode::Unary, asmb::Operand operand = {});
  void append_instruction(pep::SharedOpBehavior behavior, pep::AddrMode mode = pep::AddrMode::Unary,
                          asmb::Operand operand = {});
  void append_instruction(pep::SharedOpBehavior behavior, regalloc::RegisterID reg, const ValueLocation &location);
  void append_instruction(pep::SharedOpBehavior behavior, const ValueLocation &location);
  // Copies a byte or word, overwriting the register.
  void append_move(regalloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to, u8 bytes);
  // Computes the address of an s mode operand in A.
  void append_stack_address(const asmb::Operand &operand);

  // Returns null for the entry block.
  core::symbol::Entry *block_label(const tac::Block &block) const { return _block_labels[block.id]; }
  // Returns a label for branches within the code of one IL instruction, or null in a dry run.
  core::symbol::Entry *next_local_label();
  void append_label(core::symbol::Entry *label);
  void append_branch(pep::SharedOpBehavior behavior, const tac::Block &target);
  void append_branch(pep::SharedOpBehavior behavior, core::symbol::Entry *label);
  // Appends a word holding the label's address.
  void append_address(core::symbol::Entry *label);

  // Reserves the frame, which the CFA offsets of later instructions include.
  void append_prologue(u32 frame_size);
  // Frees the frame and returns. Instructions appended later still count the frame.
  void append_epilogue(u32 frame_size);

  void copy_register(regalloc::RegisterID from, regalloc::RegisterID to);
  void push(regalloc::RegisterID reg);
  void pop(regalloc::RegisterID reg);
  void drop_word();
  // Moves SP down. Appends nothing for 0.
  void reserve_bytes(u32 bytes);
  // Undoes reserve_bytes() or push().
  void drop_bytes(u32 bytes);
  // Appends a RET to the address in the word at SP.
  void return_to_pushed_address();
  // Returns the stack location a number of bytes above the current SP.
  ValueLocation stack_location(u32 offset = 0) const;
  // Returns the word just pushed for a value in a register, and otherwise the location. Callers must push A before X.
  ValueLocation saved_location(const ValueLocation &location, bool x_pushed) const;
  // Returns the operand counted from the current SP instead of SP after the prologue.
  asmb::Operand offset_from_sp(const asmb::Operand &operand) const { return with_offset(operand, _pushed); }

private:
  // Appends an ADDSP or SUBSP. Appends nothing for 0.
  void append_stack_adjustment(pep::SharedOpBehavior behavior, u32 bytes);

  asmb::Streamer<asmb_pep::Instruction> &_streamer;
  // Indexed by Block::id.
  std::vector<core::symbol::Entry *> _block_labels;
  // Bytes reserved by append_prologue().
  u32 _frame_size = 0;
  // Bytes reserved below the frame by reserve_bytes().
  u32 _pushed = 0;
  // True while selecting a volatile load or store.
  bool _is_volatile = false;
  // True while the builder only counts the bytes of code.
  bool _dry_run = false;
  u32 _dry_run_bytes = 0;
};

} // namespace pepp::tc::backend::pep10
