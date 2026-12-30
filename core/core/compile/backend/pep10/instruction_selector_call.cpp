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

#include <algorithm>
#include <span>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10::detail {

namespace {
bool can_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size) {
  return is_known_address(source) && is_known_address(destination) && size <= 2 * word_bytes;
}

// Overwrites the register. Callers must pass known addresses.
void append_copy_by_pieces(MachineIRBuilder &builder, const ValueLocation &source, const ValueLocation &destination,
                           u32 size, regalloc::RegisterID scratch) {
  for (u32 offset = 0; offset < size; offset += word_bytes) {
    const u8 bytes = std::min<u32>(size - offset, word_bytes);
    const ValueLocation from = memory_location(with_offset(source, offset));
    const ValueLocation to = memory_location(with_offset(destination, offset));
    builder.append_move(scratch, from, to, bytes);
  }
}

// Copies from the end, overwriting A and X. Callers must pass addresses that are known or stored on the stack.
void append_copy_loop(MachineIRBuilder &builder, const ValueLocation &source, const ValueLocation &destination,
                      u32 size) {
  const ValueLocation from = indexed_memory_location(source), to = indexed_memory_location(destination);

  // Copy from the end, so that the loop needs no compare. For odd and even sizes, the SUBX after the word at offset 0
  // borrows and ends the loop.
  const bool odd = size % word_bytes;
  builder.append_instruction(LDW, register_x, pep::AddrMode::I, word_immediate(size - (odd ? 1 : word_bytes)));
  if (odd) {
    builder.append_move(register_a, from, to, 1);
    if (size > 1) builder.append_instruction(SUB, register_x, pep::AddrMode::I, word_immediate(word_bytes));
  }
  const u32 words = size / word_bytes;
  if (words == 1) builder.append_move(register_a, from, to, word_bytes);
  else if (words > 1) {
    core::symbol::Entry *loop = builder.next_local_label();
    builder.append_label(loop);
    builder.append_move(register_a, from, to, word_bytes);
    builder.append_instruction(SUB, register_x, pep::AddrMode::I, word_immediate(word_bytes));
    builder.append_branch(BRC, loop);
  }
}

// Overwrites A and X. Callers must reserve the bytes at the offset and, if a register holds the argument's address,
// store it there first.
void append_byval_copy(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref argument, u32 size,
                       u32 stack_offset) {
  ValueLocation from = vrm.location_of(argument);
  // select_call() stored a register-held address at the stack offset, so read it there. The copy loop overwrites that
  // word last.
  if (from.reg) from = builder.stack_location(stack_offset);
  const ValueLocation to{.slot_address = builder.stack_location(stack_offset).operand};
  if (can_copy_by_pieces(from, to, size)) append_copy_by_pieces(builder, from, to, size, register_a);
  else append_copy_loop(builder, from, to, size);
}

// Copies to the memory at the caller's hidden pointer. Overwrites A and X.
void append_result_copy(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref address) {
  const u32 size = vrm.info().module.types.at(vrm.info().fn.signature.result.aggregate.value).layout.size;
  const ValueLocation source = vrm.location_of(address);
  if (source.reg) builder.push(source.reg);
  append_copy_loop(builder, source.reg ? builder.stack_location() : source, vrm.hidden_pointer_location(), size);
  if (source.reg) builder.drop_word();
}
} // namespace

void select_blit(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const u32 size = ins.op.size();
  const ValueLocation source = vrm.location_of(ins.args[0]), destination = vrm.location_of(ins.args[1]);
  if (can_copy_by_pieces(source, destination, size)) {
    const ScratchRegister scratch = scavenge_register(vrm, builder, point);
    append_copy_by_pieces(builder, source, destination, size, scratch.reg);
    if (scratch.pushed) builder.pop(scratch.reg);
  } else {
    // The loop overwrites A and X.
    const auto must_push = [&](regalloc::RegisterID reg) {
      return reg == source.reg || reg == destination.reg || vrm.is_register_used(reg, point);
    };
    const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
    if (a_pushed) builder.push(register_a);
    if (x_pushed) builder.push(register_x);

    append_copy_loop(builder, builder.saved_location(source, x_pushed), builder.saved_location(destination, x_pushed),
                     size);
    if (x_pushed) restore(vrm, builder, register_x, point);
    if (a_pushed) restore(vrm, builder, register_a, point);
  }
}

void select_call(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::CallSite &call = tac::call_site(vrm.info().fn, ins);
  const std::span<const tac::AbiParam> params = call.signature.params;
  const DataLayout &layout = vrm.info().module.subtarget.layout;
  const ValueLocation callee = vrm.location_of(ins.args[0]);
  if (callee.slot_address) unsupported("a call to a stack address");
  const bool is_indirect = callee.mode != pep::AddrMode::I;
  const ArgumentLocations locations = locate_arguments(call.signature, vrm.info().module);
  const tac::TypeID result_type = call.signature.result.aggregate;
  const bool result_in_memory = returns_in_memory(call.signature, layout);
  // True if the code before CALL needs A to copy a byval argument, pass the hidden result pointer, or copy SP to X.
  const bool uses_a_before_call =
      is_indirect || result_in_memory || std::ranges::any_of(params, &tac::AbiParam::is_byval);
  const bool arrives_in_a = !call.args.empty() && locations.arguments[0].reg == register_a;
  const regalloc::RegisterID first_argument_reg =
      arrives_in_a ? vrm.location_of(call.args[0]).reg : regalloc::RegisterID{};
  // The code before CALL may overwrite A and X. If it needs A, push the register holding the first argument, and load A
  // from the pushed word just before CALL.
  const regalloc::RegisterID reload_reg = uses_a_before_call ? first_argument_reg : regalloc::RegisterID{};

  // The callee may overwrite A and X. A push keeps both, so arguments remain readable there.
  // CALL cannot read a register, so also push a register holding the pointer.
  const auto must_push = [&](regalloc::RegisterID reg) {
    return reg == reload_reg || reg == callee.reg || vrm.is_register_used(reg, point);
  };
  const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
  if (a_pushed) builder.push(register_a);
  if (x_pushed) builder.push(register_x);
  const ValueLocation saved_argument = builder.saved_location({reload_reg}, x_pushed),
                      saved_callee = builder.saved_location(callee, x_pushed);

  // Reserve memory above the arguments for a result with no slot, since the callee writes it anyway.
  const bool discards_result = result_in_memory && (!ins.to || !vrm.has_slot_label(ins.to.tmp_id()));
  u32 discarded_result_bytes = 0;
  if (discards_result) {
    const u32 size = result_type ? vrm.info().module.types.at(result_type.value).layout.size
                                 : tac::promoted_size(call.signature.result.type, layout);
    discarded_result_bytes = bits::align_up(size, word_bytes);
  }
  // CALL indexes only by X, and MOVSPA writes only A, so a call through a pointer copies SP to X through a scratch
  // word.
  const u32 scratch_offset = locations.stack_bytes + discarded_result_bytes;
  const u32 reserved_bytes = scratch_offset + (is_indirect ? word_bytes : 0);
  builder.reserve_bytes(reserved_bytes);
  // Any word will do for an undef argument that needs no extension. For one that does, location_of() supplies an
  // extended 0.
  const auto needs_placement = [&](std::size_t i) {
    return call.args[i] != tac::undef || needs_extension(params[i].type, layout);
  };
  const auto needs_store = [&](std::size_t i) { return !locations.arguments[i].reg && needs_placement(i); };
  const auto store_argument = [&](std::size_t i, regalloc::RegisterID reg) {
    builder.append_instruction(STW, reg, builder.stack_location(locations.arguments[i].stack_offset));
  };
  // Store stack arguments already in registers first, since the loads below overwrite A or X.
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (const regalloc::RegisterID reg = vrm.location_of(call.args[i]).reg; reg && needs_store(i))
      store_argument(i, reg);

  // Keep a first argument in A by loading the stack arguments into X, unless the code before CALL reloads A anyway.
  const regalloc::RegisterID scratch_reg =
      first_argument_reg == register_a && !uses_a_before_call ? register_x : register_a;
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (needs_store(i) && !params[i].is_byval() && !vrm.location_of(call.args[i]).reg) {
      const u32 size = tac::promoted_size(params[i].type, layout);
      if (size <= word_bytes) {
        load(vrm, builder, call.args[i], scratch_reg);
        store_argument(i, scratch_reg);
      } else {
        append_word_stores(vrm, builder, call.args[i], size,
                           builder.stack_location(locations.arguments[i].stack_offset), scratch_reg);
      }
    }
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (params[i].is_byval() && call.args[i] != tac::undef) {
      const u32 size = vrm.info().module.types.at(params[i].aggregate.value).layout.size;
      append_byval_copy(vrm, builder, call.args[i], size, locations.arguments[i].stack_offset);
    }
  if (result_in_memory) {
    // A record's temporary holds the address of the result, but a wide scalar's slot holds the result itself.
    if (discards_result) builder.append_stack_address(builder.stack_location(locations.stack_bytes).operand);
    else if (result_type) load(vrm, builder, ins.to, register_a);
    else builder.append_stack_address(vrm.slot_location(ins.to.tmp_id()).operand);
    // locate_arguments() reserves stack offset 0 for the hidden pointer.
    builder.append_instruction(STW, register_a, builder.stack_location());
  }
  if (is_indirect) {
    // Copy SP to X before loading the first argument, since the copy overwrites A.
    builder.append_instruction(MOVSPA);
    const ValueLocation scratch_word = builder.stack_location(scratch_offset);
    builder.append_instruction(STW, register_a, scratch_word);
    builder.append_instruction(LDW, register_x, scratch_word);
  }
  if (reload_reg) builder.append_instruction(LDW, register_a, saved_argument);
  else if (arrives_in_a && needs_placement(0)) load(vrm, builder, call.args[0], register_a);

  // X holds SP, so CALL indexed by X jumps to the address in the pointer's stack word.
  if (is_indirect) builder.append_instruction(CALL, pep::AddrMode::X, builder.offset_from_sp(saved_callee.operand));
  else builder.append_instruction(CALL, callee);
  builder.drop_bytes(reserved_bytes);
  if (ins.to && !result_in_memory) {
    const tac::TmpID to = ins.to.tmp_id();
    if (const regalloc::RegisterID reg = vrm.assigned_register(to)) builder.copy_register(register_a, reg);
    else if (vrm.is_read(to) && tac::size_of(ins.cls) <= word_bytes)
      builder.append_instruction(STW, register_a, vrm.slot_location(to));
    else if (vrm.is_read(to)) {
      builder.append_instruction(STW, register_a, vrm.word_location(ins.to, 0));
      builder.append_instruction(STW, register_x, vrm.word_location(ins.to, 1));
    }
  }
  if (x_pushed) restore(vrm, builder, register_x, point);
  if (a_pushed) restore(vrm, builder, register_a, point);
}

void append_return_value(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref value) {
  const tac::Signature &signature = vrm.info().fn.signature;
  if (signature.result.aggregate) return append_result_copy(vrm, builder, value);

  const u32 size = tac::promoted_size(signature.result.type, vrm.info().module.subtarget.layout);
  if (returns_in_memory(signature, vrm.info().module.subtarget.layout)) {
    // No mode addresses memory through A, so hold the hidden pointer in X.
    builder.append_instruction(LDW, register_x, vrm.hidden_pointer_location());
    append_word_stores(vrm, builder, value, size, memory_location({register_x}), register_a);
  } else if (size > word_bytes) {
    builder.append_instruction(LDW, register_x, vrm.word_location(value, 1));
    builder.append_instruction(LDW, register_a, vrm.word_location(value, 0));
  } else load(vrm, builder, value, register_a);
}

} // namespace pepp::tc::backend::pep10::detail
