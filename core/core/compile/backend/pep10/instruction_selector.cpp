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

#include "core/compile/backend/pep10/instruction_selector.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10::detail {

namespace {
bool is_all_ones(const tac::Function &fn, tac::Ref ref) {
  const auto integer = tac::integer_constant(fn, ref);
  return integer && (*integer & bits::mask(word_bytes)) == bits::mask(word_bytes);
}

u8 access_bytes(const tac::Ins &ins) {
  const u32 bytes = tac::load_store_size(ins);
  if (bytes > word_bytes) unsupported(fmt::format("a {} of {} bytes", tac::opcode_info(ins.op.opcode).name, bytes));
  return bytes;
}

// Returns true for a value in d or s mode, where with_offset() reaches each byte.
bool is_word_in_memory(const ValueLocation &location) {
  return location.mode == pep::AddrMode::D || location.mode == pep::AddrMode::S;
}

// Preserves the registers live after the instruction or terminator.
void copy(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref from, tac::TmpID to, tac::ProgramPoint point) {
  if (from == tac::Ref::tmp(to)) return;
  else if (const regalloc::RegisterID reg = vrm.assigned_register(to)) return load(vrm, builder, from, reg);
  const ScratchRegister value = register_for_value(vrm, builder, vrm.location_of(from), point);
  load(vrm, builder, from, value.reg);
  builder.append_instruction(STW, value.reg, vrm.slot_location(to));
  if (value.pushed) builder.pop(value.reg);
}

void select_arithmetic(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::TmpID to = ins.to.tmp_id();
  if (tac::size_of(ins.cls) > word_bytes) return select_wide_arithmetic(vrm, builder, ins, point);
  // Copy only the index, since each load or store through the pointer adds the rest.
  else if (const tac::IndexedAddress *indexed = vrm.find_indexed_address(to))
    return copy(vrm, builder, tac::Ref::tmp(indexed->index), to, point);

  tac::Ref left = ins.args[0], right = ins.args[1];
  const bool is_xor = ins.op.opcode == tac::Opcode::Xor;
  if (is_xor && is_all_ones(vrm.info().fn, left)) std::swap(left, right);
  // NOT is unary, so drop the all-ones operand of the xor.
  const bool is_complement = is_xor && is_all_ones(vrm.info().fn, right);
  if (is_complement) right = {};

  const ScratchRegister scratch = scratch_register(vrm, builder, ins, point);

  // Swap the operands if the right one is a slot address, which no instruction reads, or is in the scratch register,
  // which loading the left one overwrites. Keep the order if the left one is a slot address. A swapped sub computes
  // a - b as -b + a.
  bool negate = false;
  if (right && !vrm.location_of(left).slot_address &&
      (vrm.location_of(right).slot_address || vrm.location_of(right).reg == scratch.reg)) {
    std::swap(left, right);
    negate = ins.op.opcode == tac::Opcode::Sub;
  }
  const ValueLocation right_location = right ? vrm.location_of(right) : ValueLocation{};
  // A right slot address implies a left one, so computing it in the scratch register overwrites neither.
  if (right_location.slot_address) load(vrm, builder, right, scratch.reg);
  // No instruction reads two registers, so push a right operand held in one. Both operands may be the same temporary,
  // so push before negating.
  const regalloc::RegisterID right_reg = right_location.slot_address ? scratch.reg : right_location.reg;
  if (right_reg) builder.push(right_reg);
  load(vrm, builder, left, scratch.reg);
  if (negate) builder.append_instruction(NEG, scratch.reg);

  if (is_complement) builder.append_instruction(NOT, scratch.reg);
  else if (!right) builder.append_instruction(NEG, scratch.reg);
  else
    builder.append_instruction(arithmetic_behavior(negate ? tac::Opcode::Add : ins.op.opcode), scratch.reg,
                               right_reg ? builder.stack_location() : right_location);

  if (!vrm.assigned_register(to)) builder.append_instruction(STW, scratch.reg, vrm.slot_location(to));
  if (right_reg) builder.drop_word();
  if (scratch.pushed) builder.pop(scratch.reg);
}

// Sign-extends the low byte. Callers must clear the high byte first.
void append_sign_extension(MachineIRBuilder &builder, regalloc::RegisterID reg) {
  const asmb::Immediate sign_bit = word_immediate(0x80, asmb::Radix::Hexadecimal);
  builder.append_instruction(XOR, reg, pep::AddrMode::I, sign_bit);
  builder.append_instruction(SUB, reg, pep::AddrMode::I, sign_bit);
}

// Rejects a floating-point class and a cmp with a wide result. Accepts every class for a copy or load.
void check_class(const tac::Ins &ins) {
  const bool is_move = ins.op.opcode == tac::Opcode::Copy || ins.op.opcode == tac::Opcode::Load;
  if (tac::size_of(ins.cls) > word_bytes && !is_move && (!tac::is_wide(ins.cls) || ins.op.opcode == tac::Opcode::Cmp))
    unsupported(
        fmt::format("the operation {} on the class {}", tac::opcode_info(ins.op.opcode).name, tac::to_string(ins.cls)));
}

// Returns true if a use reads the result from its own register or slot, or if the instruction is a volatile load.
bool needs_result(const VirtRegMap &vrm, const tac::Ins &ins) {
  const tac::TmpID to = ins.to.tmp_id();
  // We recompute a known value at each use.
  if (vrm.info().base_offsets.find(to)) return false;
  // A volatile load must access memory even if nothing reads its result.
  else if (!vrm.is_read(to) && !tac::is_volatile(ins.op)) return false;
  // Every use of a load with equivalent memory can read that memory.
  else return !vrm.equivalent_memory_location(to);
}

// Loads the value, and extends a byte or word to the class of the result.
void select_load(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  if (tac::load_store_size(ins) > word_bytes) return select_wide_access(vrm, builder, ins, point);
  const tac::TmpID to = ins.to.tmp_id();
  const u8 bytes = access_bytes(ins);
  const ScratchRegister scratch = scratch_register(vrm, builder, ins, point);
  const ValueLocation address = vrm.location_of(ins.args[0]);
  const std::optional<ValueLocation> indexed = vrm.indexed_location(ins.args[0]);
  const bool pointer_pushed = !indexed && address.reg == register_a;
  const bool x_pushed = indexed && address.reg != register_x && vrm.is_register_used(register_x, point);
  if (pointer_pushed) builder.push(register_a);
  if (x_pushed) builder.push(register_x);
  if (indexed) load(vrm, builder, ins.args[0], register_x);
  builder.append_instruction(load_behavior(bytes), scratch.reg,
                             indexed ? *indexed : memory_location(pointer_pushed ? builder.stack_location() : address));
  if (bytes == 1 && is_signed(ins.op.type())) append_sign_extension(builder, scratch.reg);
  if (!vrm.assigned_register(to) && vrm.is_read(to)) {
    builder.append_instruction(STW, scratch.reg, vrm.word_location(ins.to, 0));
    append_high_words(vrm, builder, ins, scratch.reg, 1);
  }
  if (x_pushed) builder.pop(register_x);
  if (pointer_pushed) builder.drop_word();
  if (scratch.pushed) builder.pop(scratch.reg);
}

void select_indexed_store(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins,
                          tac::ProgramPoint point, const ValueLocation &memory) {
  // find_indexed_addresses() skips a pointer that is also the stored value.
  if (ins.args[0] == ins.args[1]) throw std::logic_error("InstructionSelector: an indexed store of its own pointer");
  const ValueLocation value = vrm.location_of(ins.args[0]), index = vrm.location_of(ins.args[1]);
  // Only X can index, so store the value from A.
  const bool a_pushed = value.reg != register_a && (index.reg == register_a || vrm.is_register_used(register_a, point));
  const bool x_pushed = index.reg != register_x && (value.reg == register_x || vrm.is_register_used(register_x, point));
  if (a_pushed) builder.push(register_a);
  if (x_pushed) builder.push(register_x);
  if (index.reg != register_x) builder.append_instruction(LDW, register_x, builder.saved_location(index, x_pushed));
  if (value.reg == register_x) builder.append_instruction(LDW, register_a, builder.saved_location(value, x_pushed));
  else load(vrm, builder, ins.args[0], register_a);
  builder.append_instruction(store_behavior(access_bytes(ins)), register_a, memory);
  if (x_pushed) restore(vrm, builder, register_x, point);
  if (a_pushed) restore(vrm, builder, register_a, point);
}

// Stores the low bytes of the value. Callers must not pass a pointer holding only its index.
void append_store(const VirtRegMap &vrm, MachineIRBuilder &builder, const ValueLocation &value,
                  const ValueLocation &pointer, u8 bytes, tac::ProgramPoint point) {
  const ScratchRegister scratch = register_for_value(vrm, builder, value, point);
  // Push the pointer if it is in A, or if loading the value would overwrite it.
  const bool pointer_pushed = pointer.reg == register_a || (pointer.reg == scratch.reg && !value.reg);
  if (pointer_pushed) builder.push(pointer.reg);
  load(builder, value, scratch.reg);
  builder.append_instruction(store_behavior(bytes), scratch.reg,
                             memory_location(pointer_pushed ? builder.stack_location() : pointer));
  if (pointer_pushed) builder.drop_word();
  if (scratch.pushed) builder.pop(scratch.reg);
}

void select_store(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::Ref value = ins.args[0];
  // Append nothing to store undef, since any value will do. If volatile, the store must still access memory.
  if (value == tac::undef && !tac::is_volatile(ins.op)) return;
  else if (tac::load_store_size(ins) > word_bytes) return select_wide_access(vrm, builder, ins, point);
  else if (const auto indexed = vrm.indexed_location(ins.args[1]))
    return select_indexed_store(vrm, builder, ins, point, *indexed);
  append_store(vrm, builder, vrm.location_of(value), vrm.location_of(ins.args[1]), access_bytes(ins), point);
}

void select_vastart(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  append_store(vrm, builder, vrm.unnamed_arguments_address(), vrm.location_of(ins.args[0]), word_bytes, point);
}

// Clears the register's high byte. Callers must pass a value of at most a word.
void load_low_byte(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref ref, regalloc::RegisterID reg) {
  const ValueLocation from = vrm.location_of(ref);
  // Memory holds the low byte of a word at offset 1, and LDBr clears the high byte of the register.
  if (is_word_in_memory(from)) builder.append_instruction(LDB, reg, with_offset(from, 1));
  else {
    load(vrm, builder, ref, reg);
    builder.append_instruction(AND, reg, pep::AddrMode::I, word_immediate(bits::mask(1), asmb::Radix::Hexadecimal));
  }
}

// Extends an integer of 8, 16 or 32 bits by the signedness of the data type.
void select_ext(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::TmpID to = ins.to.tmp_id();
  const tac::Ref operand = ins.args[0];
  const tac::DataType type = ins.op.type();
  const u32 source_words = type.bits == 32 ? 2 : 1;
  const ScratchRegister scratch = scratch_register(vrm, builder, ins, point);
  if (source_words == 2) {
    for (u32 word = 0; word < source_words; ++word)
      builder.append_move(scratch.reg, vrm.word_location(operand, word), vrm.word_location(ins.to, word), word_bytes);
  } else {
    if (type.bits == 8) {
      load_low_byte(vrm, builder, operand, scratch.reg);
      if (is_signed(type)) append_sign_extension(builder, scratch.reg);
    } else load(vrm, builder, operand, scratch.reg);
    if (!vrm.assigned_register(to)) builder.append_instruction(STW, scratch.reg, vrm.word_location(ins.to, 0));
  }
  append_high_words(vrm, builder, ins, scratch.reg, source_words);
  if (scratch.pushed) builder.pop(scratch.reg);
}

// Callers must pass shl, shr or sar, and a count from 1 to 15.
void append_shift(MachineIRBuilder &builder, tac::Opcode opcode, regalloc::RegisterID reg, u32 count) {
  if (opcode == tac::Opcode::Sar && count == word_bits - 1) return append_sign_copies(builder, reg);

  // A rotation passes through C, so it cycles 17 bits. A large shl or shr takes fewer instructions as a rotation in the
  // opposite direction. shr reaches that point first, since its ASRr form also needs an ANDr.
  const bool rotates = (opcode == tac::Opcode::Shl && count > 10) || (opcode == tac::Opcode::Shr && count > 8);
  const pep::SharedOpBehavior behavior = opcode == tac::Opcode::Shl ? (rotates ? ROR : ASL) : (rotates ? ROL : ASR);
  for (u32 step = 0; step < (rotates ? word_bits + 1 - count : count); ++step)
    builder.append_instruction(behavior, reg);

  // Clear the vacated bits, which hold sign copies after ASRr, or wrapped bits and C after a rotation.
  if (opcode == tac::Opcode::Shr || rotates) {
    const u64 ones = bits::mask(word_bytes), kept = opcode == tac::Opcode::Shl ? ones << count : ones >> count;
    builder.append_instruction(AND, reg, pep::AddrMode::I, word_immediate(kept & ones, asmb::Radix::Hexadecimal));
  }
}

// Shifts by a constant count. Appends nothing if the count is negative or at least the width.
void select_shift(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const std::optional<i64> constant = tac::integer_constant(vrm.info().fn, ins.args[1]);
  // expand_libcalls turns a shift by a variable count into a call.
  if (!constant) unsupported("a shift by a variable count");
  // A shift by the operand's width or more has an undefined result, so any value will do. The cast to u64 makes a
  // negative count exceed every width.
  if (static_cast<u64>(*constant) >= 8 * tac::size_of(ins.cls)) return;
  const u32 count = static_cast<u32>(*constant);
  if (tac::size_of(ins.cls) > word_bytes) return select_wide_shift(vrm, builder, ins, point, count);

  const tac::TmpID to = ins.to.tmp_id();
  const tac::Ref operand = ins.args[0];
  const ScratchRegister scratch = scratch_register(vrm, builder, ins, point);
  const ValueLocation from = vrm.location_of(operand);
  // append_shifted_word() reads only memory and immediates, so use load() for a register or stack address.
  if (from.reg || from.slot_address) {
    load(vrm, builder, operand, scratch.reg);
    if (count != 0) append_shift(builder, ins.op.opcode, scratch.reg, count);
  } else append_shifted_word(builder, ins.op.opcode, from, scratch.reg, count);
  if (!vrm.assigned_register(to)) builder.append_instruction(STW, scratch.reg, vrm.slot_location(to));
  if (scratch.pushed) builder.pop(scratch.reg);
}

void select_copy(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::TmpID to = ins.to.tmp_id();
  // Any value will do for a copy of undef.
  if (ins.args[0] == tac::undef || (!builder.is_dry_run() && vrm.shares_slot(ins.args[0], to))) return;
  else if (tac::size_of(ins.cls) > word_bytes) select_wide_copy(vrm, builder, ins, point);
  else copy(vrm, builder, ins.args[0], to, point);
}
} // namespace

void append_shifted_word(MachineIRBuilder &builder, tac::Opcode opcode, const ValueLocation &from,
                         regalloc::RegisterID reg, u32 count) {
  if (opcode == tac::Opcode::Shr && count >= 8 && count <= 14 && is_word_in_memory(from)) {
    // LDBr zero-extends the high byte, so ASRr needs no ANDr. A shift by 15 is shorter as a rotation.
    builder.append_instruction(LDB, reg, from);
    if (count > 8) append_shift(builder, tac::Opcode::Sar, reg, count - 8);
  } else {
    builder.append_instruction(LDW, reg, from);
    if (count != 0) append_shift(builder, opcode, reg, count);
  }
}

void append_sign_copies(MachineIRBuilder &builder, regalloc::RegisterID reg) {
  // ASLr moves the sign into C, which LDWr keeps.
  builder.append_instruction(ASL, reg);
  builder.append_instruction(LDW, reg, pep::AddrMode::I, word_immediate(0));
  builder.append_instruction(ROL, reg);
  builder.append_instruction(NEG, reg);
}

ScratchRegister scratch_register(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins,
                                 tac::ProgramPoint point) {
  if (const regalloc::RegisterID reg = vrm.assigned_register(ins.to.tmp_id())) return {reg};
  const std::span<const tac::TmpID> live = vrm.info().liveness.live_after(point);
  for (const tac::Ref operand : ins.args) {
    if (!operand.is_tmp() || std::ranges::find(live, operand.tmp_id()) != live.end()) continue;
    else if (const regalloc::RegisterID reg = vrm.location_of(operand).reg) return {reg};
  }
  return scavenge_register(vrm, builder, point);
}

ScratchRegister scavenge_register(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::ProgramPoint point) {
  for (const regalloc::RegisterID reg : {register_a, register_x})
    if (!vrm.is_register_used(reg, point)) return {reg};
  builder.push(register_a);
  return {.reg = register_a, .pushed = true};
}

void load(MachineIRBuilder &builder, const ValueLocation &from, regalloc::RegisterID reg) {
  if (from.reg) builder.copy_register(from.reg, reg);
  else if (!from.slot_address) builder.append_instruction(LDW, reg, from);
  // MOVSPA writes only A, so compute a slot address there.
  else if (reg == register_a) builder.append_stack_address(*from.slot_address);
  else {
    builder.push(register_a);
    builder.append_stack_address(*from.slot_address);
    builder.copy_register(register_a, reg);
    builder.pop(register_a);
  }
}

ScratchRegister register_for_value(const VirtRegMap &vrm, MachineIRBuilder &builder, const ValueLocation &value,
                                   tac::ProgramPoint point) {
  if (value.reg) return {value.reg};
  else return scavenge_register(vrm, builder, point);
}

void restore(const VirtRegMap &vrm, MachineIRBuilder &builder, regalloc::RegisterID reg, tac::ProgramPoint point) {
  if (vrm.is_register_used(reg, point)) builder.pop(reg);
  else builder.drop_word();
}

} // namespace pepp::tc::backend::pep10::detail

namespace pepp::tc::backend::pep10 {

using namespace detail;

InstructionSelector::InstructionSelector(const FunctionLoweringInfo &info, const FrameLayout &frame,
                                         std::span<core::symbol::Entry *const> labels,
                                         asmb::Streamer<asmb_pep::Instruction> &streamer)
    : _info(info), _frame(frame), _labels(labels), _next_blocks(info.fn.blocks.size()), _builder(info.fn, streamer) {
  for (std::size_t i = 1; i < info.block_order.size(); ++i)
    _next_blocks[info.block_order[i - 1]->id] = info.block_order[i];
}

void InstructionSelector::select_function(std::span<const regalloc::RegisterID> registers) {
  const VirtRegMap vrm(_info, _frame, _labels, registers, _builder.context());
  const tac::Function &fn = _info.fn;

  if (fn.section.name) unsupported("a function in a non-default section");
  append_label(_builder.streamer(), _info.module.names.text(fn.name), fn.linkage);

  // The prologue takes the first location recorded in the function (e.g., a parameter's), but no lexical block.
  set_current_location(tac::SourceLocationID{1});
  set_current_location({});
  append_prologue(vrm);
  for (const tac::Block *block : _info.block_order) {
    if (core::symbol::Entry *label = _builder.block_label(*block)) _builder.append_label(label);
    for (u32 i = 0; i <= block->ins.size(); ++i) select(vrm, tac::ProgramPoint{block, i});
  }
}

u32 InstructionSelector::size_in_bytes(tac::ProgramPoint point, std::span<const regalloc::RegisterID> registers) {
  const VirtRegMap vrm(_info, _frame, _labels, registers, _builder.context());
  return _builder.dry_run_size_in_bytes([&] { select(vrm, point); });
}

u32 InstructionSelector::prologue_size_in_bytes(std::span<const regalloc::RegisterID> registers) {
  const VirtRegMap vrm(_info, _frame, _labels, registers, _builder.context());
  return _builder.dry_run_size_in_bytes([&] { append_prologue(vrm); });
}

void InstructionSelector::set_current_location(tac::SourceLocationID id) {
  auto &streamer = _builder.streamer();
  if (const auto *location = _info.fn.find_location(id, streamer.context().sources()))
    streamer.set_current_location(*location);
  else streamer.set_current_location(streamer.current_location().source);
}

void InstructionSelector::append_prologue(const VirtRegMap &vrm) {
  _builder.append_prologue(_frame.size);
  const ArgumentLocations locations = locate_arguments(_info.fn.signature, _info.module);
  // Move the parameters in order, since loading a later one may overwrite A, where the first argument arrives.
  for (std::size_t i = 0; i < locations.arguments.size(); ++i) {
    const tac::TmpID param = _info.fn.entry()->params.at(i);
    // A byval parameter needs no move, since we recompute its address at each use.
    if (_info.base_offsets.find(param)) continue;
    const regalloc::RegisterID argument_reg = locations.arguments[i].reg, param_reg = vrm.assigned_register(param);
    if (argument_reg && param_reg) _builder.copy_register(argument_reg, param_reg);
    else if (argument_reg && vrm.is_read(param))
      _builder.append_instruction(STW, argument_reg, vrm.slot_location(param));
    // A stack argument is already in its slot, so only a parameter with a register needs a load.
    else if (param_reg) _builder.append_instruction(LDW, param_reg, vrm.slot_location(param));
  }
}

void InstructionSelector::select(const VirtRegMap &vrm, tac::ProgramPoint point) {
  set_current_location(point.location());
  _builder.set_volatile(point.ins() && tac::is_volatile(point.ins()->op));
  if (!point.ins())
    return select_terminator(vrm, _builder, point.block->terminator, point, _next_blocks[point.block->id]);
  const tac::Ins &ins = *point.ins();
  const auto select_result = [&](const auto &select_operation) {
    check_class(ins);
    if (needs_result(vrm, ins)) select_operation(vrm, _builder, ins, point);
  };
  switch (ins.op.opcode) {
  // The frame layout already reserves an Alloc's memory.
  case tac::Opcode::Alloc: [[fallthrough]];
  case tac::Opcode::Nop: return;
  // A store, blit or vastart has no result, and a call has an effect even if nothing reads its result.
  case tac::Opcode::Store: return select_store(vrm, _builder, ins, point);
  case tac::Opcode::Blit: return select_blit(vrm, _builder, ins, point);
  case tac::Opcode::Call: return select_call(vrm, _builder, ins, point);
  case tac::Opcode::Vastart: return select_vastart(vrm, _builder, ins, point);
  case tac::Opcode::Load: return select_result(select_load);
  case tac::Opcode::Add: [[fallthrough]];
  case tac::Opcode::Sub: [[fallthrough]];
  case tac::Opcode::Neg: [[fallthrough]];
  case tac::Opcode::And: [[fallthrough]];
  case tac::Opcode::Or: [[fallthrough]];
  case tac::Opcode::Xor: return select_result(select_arithmetic);
  case tac::Opcode::Cmp: return select_result(select_cmp);
  case tac::Opcode::Ext: return select_result(select_ext);
  case tac::Opcode::Trunc: return select_result(select_wide_copy);
  case tac::Opcode::Shl: [[fallthrough]];
  case tac::Opcode::Shr: [[fallthrough]];
  case tac::Opcode::Sar: return select_result(select_shift);
  case tac::Opcode::Copy: return select_result(select_copy);
  default: unsupported(fmt::format("the operation {}", tac::opcode_info(ins.op.opcode).name));
  }
}

} // namespace pepp::tc::backend::pep10
