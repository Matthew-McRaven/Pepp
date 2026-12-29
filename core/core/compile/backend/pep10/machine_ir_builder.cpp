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

#include "core/compile/backend/pep10/machine_ir_builder.hpp"
#include <stdexcept>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"

namespace pepp::tc::backend::pep10 {

using enum pep::SharedOpBehavior;

MachineIRBuilder::MachineIRBuilder(const tac::Function &fn, asmb::Streamer<asmb_pep::Instruction> &streamer)
    : _streamer(streamer), _block_labels(fn.blocks.size()) {
  // The entry block is never a successor, so only later blocks need a label.
  for (std::size_t i = 1; i < _block_labels.size(); ++i) _block_labels[i] = context().local_symbol();
}

void MachineIRBuilder::append_instruction(pep::SharedOpBehavior behavior, regalloc::RegisterID reg, pep::AddrMode mode,
                                          asmb::Operand operand) {
  using enum pep::AddrMode;
  const pep::InstructionDefinition *row = pep::pep10::row_of(behavior, register_of(reg));
  if (!row) throw std::logic_error("MachineIRBuilder: no instruction has the behavior and target register");
  else if (mode == INVALID) throw std::logic_error("MachineIRBuilder: the location has no addressing mode");
  if (mode == S || mode == SF || mode == SX || mode == SFX) operand = offset_from_sp(operand);
  if (_dry_run) _dry_run_bytes += pep::size_in_bytes(*row);
  else {
    auto *line =
        _streamer.append_instruction({.row = row, .mode = mode, .is_volatile = _is_volatile, .operand = operand});
    const u32 cfa_offset = return_address_bytes + _frame_size + _pushed;
    check_stack_frame_size(cfa_offset);
    line->cfa_offset = static_cast<u16>(cfa_offset);
  }
}

void MachineIRBuilder::append_instruction(pep::SharedOpBehavior behavior, pep::AddrMode mode, asmb::Operand operand) {
  append_instruction(behavior, regalloc::RegisterID{}, mode, operand);
}

void MachineIRBuilder::append_instruction(pep::SharedOpBehavior behavior, regalloc::RegisterID reg,
                                          const ValueLocation &location) {
  append_instruction(behavior, reg, location.mode, location.operand);
}

void MachineIRBuilder::append_instruction(pep::SharedOpBehavior behavior, const ValueLocation &location) {
  append_instruction(behavior, regalloc::RegisterID{}, location);
}

void MachineIRBuilder::append_move(regalloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to,
                                   u8 bytes) {
  append_instruction(load_behavior(bytes), reg, from);
  append_instruction(store_behavior(bytes), reg, to);
}

void MachineIRBuilder::append_stack_address(const asmb::Operand &operand) {
  append_instruction(MOVSPA);
  append_instruction(ADD, register_a, pep::AddrMode::I, offset_from_sp(operand));
}

core::symbol::Entry *MachineIRBuilder::next_local_label() { return _dry_run ? nullptr : context().local_symbol(); }

void MachineIRBuilder::append_label(core::symbol::Entry *label) {
  if (!_dry_run) _streamer.append_label(label);
}

void MachineIRBuilder::append_branch(pep::SharedOpBehavior behavior, const tac::Block &target) {
  append_branch(behavior, block_label(target));
}

void MachineIRBuilder::append_branch(pep::SharedOpBehavior behavior, core::symbol::Entry *label) {
  append_instruction(behavior, label_location(label));
}

void MachineIRBuilder::append_address(core::symbol::Entry *label) {
  if (_dry_run) _dry_run_bytes += word_bytes;
  else _streamer.append_data(LiteralDirective::Which::Byte2, label_location(label).operand);
}

// Copy through the stack, since no Pep/10 instruction moves one register to the other.
void MachineIRBuilder::copy_register(regalloc::RegisterID from, regalloc::RegisterID to) {
  if (from == to) return;
  push(from);
  pop(to);
}

void MachineIRBuilder::push(regalloc::RegisterID reg) {
  reserve_bytes(word_bytes);
  append_instruction(STW, reg, stack_location());
}

void MachineIRBuilder::pop(regalloc::RegisterID reg) {
  append_instruction(LDW, reg, stack_location());
  drop_word();
}

void MachineIRBuilder::append_stack_adjustment(pep::SharedOpBehavior behavior, u32 bytes) {
  if (bytes != 0) append_instruction(behavior, pep::AddrMode::I, word_immediate(bytes));
}

void MachineIRBuilder::append_prologue(u32 frame_size) {
  append_stack_adjustment(SUBSP, frame_size);
  _frame_size = frame_size;
}

void MachineIRBuilder::append_epilogue(u32 frame_size) {
  append_stack_adjustment(ADDSP, frame_size);
  _frame_size = 0;
  append_instruction(RET);
  _frame_size = frame_size;
}

void MachineIRBuilder::drop_word() { drop_bytes(word_bytes); }

void MachineIRBuilder::reserve_bytes(u32 bytes) {
  append_stack_adjustment(SUBSP, bytes);
  _pushed += bytes;
}

void MachineIRBuilder::drop_bytes(u32 bytes) {
  append_stack_adjustment(ADDSP, bytes);
  _pushed -= bytes;
}

void MachineIRBuilder::return_to_pushed_address() {
  append_instruction(RET);
  _pushed -= word_bytes;
}

ValueLocation MachineIRBuilder::stack_location(u32 offset) const {
  // append_instruction() adds _pushed, so subtract it here.
  return {{}, pep::AddrMode::S, word_immediate(u64{offset} - _pushed)};
}

ValueLocation MachineIRBuilder::saved_location(const ValueLocation &location, bool x_pushed) const {
  if (!location.reg) return location;
  else return stack_location(location.reg == register_a && x_pushed ? word_bytes : 0);
}

} // namespace pepp::tc::backend::pep10
