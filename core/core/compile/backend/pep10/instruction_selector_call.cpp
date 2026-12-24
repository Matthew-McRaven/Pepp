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
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

using namespace detail;

namespace {
// Returns true if we copy a record or array by pieces instead of in a loop.
bool can_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size) {
  return is_known_address(source) && is_known_address(destination) && size <= 2 * word_bytes;
}

bool is_byval(const ssa::AbiParam &param) { return param.purpose == ssa::ArgumentPurpose::StructArgument; }
} // namespace

void InstructionSelector::select_blit(const ssa::Ins &ins, ssa::InsSite site) {
  const u32 size = ins.op.size();
  const ValueLocation source = location_of(ins.args[0]), destination = location_of(ins.args[1]);
  if (can_copy_by_pieces(source, destination, size)) {
    const ScratchRegister work = scavenge_register(site);
    place_copy_by_pieces(source, destination, size, work.reg);
    if (work.pushed) pop(work.reg);
  } else {
    // The loop overwrites A and X, so push either one that holds an address or a value live after the site.
    const auto must_push = [&](ralloc::RegisterID reg) {
      return reg == source.reg || reg == destination.reg || is_register_used(reg, site);
    };
    const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);

    place_copy_loop(saved_location(source, x_pushed), saved_location(destination, x_pushed), size);
    if (x_pushed) restore(register_x, site);
    if (a_pushed) restore(register_a, site);
  }
}

void InstructionSelector::place_copy_by_pieces(const ValueLocation &source, const ValueLocation &destination, u32 size,
                                               ralloc::RegisterID work) {
  for (u32 offset = 0; offset < size; offset += word_bytes) {
    const u8 bytes = std::min<u32>(size - offset, word_bytes);
    const ValueLocation from = memory_location(with_offset(source, offset));
    const ValueLocation to = memory_location(with_offset(destination, offset));
    place_move(work, from, to, bytes);
  }
}

void InstructionSelector::place_copy_loop(const ValueLocation &source, const ValueLocation &destination, u32 size) {
  const ValueLocation from = indexed_memory_location(source), to = indexed_memory_location(destination);

  // Copy from the end, so that the loop needs no compare. For odd and even sizes, the SUBX after the word at offset 0
  // borrows and ends the loop.
  const bool odd = size % word_bytes;
  place(LDW, register_x, pep::AddrMode::I, word_immediate(size - (odd ? 1 : word_bytes)));
  if (odd) {
    place_move(register_a, from, to, 1);
    if (size > 1) place(SUB, register_x, pep::AddrMode::I, word_immediate(word_bytes));
  }
  const u32 words = size / word_bytes;
  if (words == 1) place_move(register_a, from, to, word_bytes);
  else if (words > 1) {
    core::symbol::Entry *loop = next_local_label();
    _streamer.append_label(loop);
    place_move(register_a, from, to, word_bytes);
    place(SUB, register_x, pep::AddrMode::I, word_immediate(word_bytes));
    place_branch(BRC, loop);
  }
}

void InstructionSelector::place_move(ralloc::RegisterID reg, const ValueLocation &from, const ValueLocation &to,
                                     u8 bytes) {
  place(load_behavior(bytes), reg, from);
  place(store_behavior(bytes), reg, to);
}

void InstructionSelector::select_call(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::CallSite &call = _info.fn.calls[ins.args[1].index];
  const std::span<const ssa::AbiParam> params = call.signature.params;
  const c::DataLayout &layout = _info.module.layout;
  const ValueLocation callee = location_of(ins.args[0]);
  if (callee.is_slot_address) unsupported("a call to a stack address");
  const bool is_indirect = callee.mode != pep::AddrMode::I;
  const ArgumentLocations locations = locate_arguments(call.signature, _info.module);
  const ssa::TypeID result_type = call.signature.result.aggregate;
  const bool result_in_memory = returns_in_memory(call.signature, layout);
  // True if the code before CALL needs A to copy a byval argument, pass the hidden result pointer, or copy SP to X.
  const bool uses_a_before_call = is_indirect || result_in_memory || std::ranges::any_of(params, is_byval);
  const bool arrives_in_a = !call.args.empty() && locations.arguments[0].reg == register_a;
  const ralloc::RegisterID first_argument_reg = arrives_in_a ? location_of(call.args[0]).reg : ralloc::RegisterID{};
  // The code before CALL may overwrite A and X. If it needs A, push the register holding the first argument, and load A
  // from the pushed word just before CALL.
  const ralloc::RegisterID reload_reg = uses_a_before_call ? first_argument_reg : ralloc::RegisterID{};

  // The callee may overwrite A and X. A push keeps both, so arguments remain readable there.
  // CALL cannot read a register, so also push a register holding the pointer.
  const auto must_push = [&](ralloc::RegisterID reg) {
    return reg == reload_reg || reg == callee.reg || is_register_used(reg, site);
  };
  const bool a_pushed = must_push(register_a), x_pushed = must_push(register_x);
  if (a_pushed) push(register_a);
  if (x_pushed) push(register_x);
  const ValueLocation saved_argument = saved_location({reload_reg}, x_pushed),
                      saved_callee = saved_location(callee, x_pushed);

  // Reserve memory above the arguments for a result with no slot, since the callee writes it anyway.
  const bool discards_result = result_in_memory && (!ins.to || !_info.labels[ins.to.index]);
  u32 discarded_result_bytes = 0;
  if (discards_result) {
    const u32 size = result_type ? _info.module.types.at(result_type.value).layout.size
                                 : promoted_size(call.signature.result.type, layout);
    discarded_result_bytes = bits::align_up(size, word_bytes);
  }
  // CALL indexes only by X, and MOVSPA writes only A, so a call through a pointer copies SP to X through a scratch
  // word.
  const u32 scratch_offset = locations.stack_bytes + discarded_result_bytes;
  const u32 reserved_bytes = scratch_offset + (is_indirect ? word_bytes : 0);
  reserve_bytes(reserved_bytes);
  // Any word will do for an undef argument that needs no extension. For one that does, location_of() supplies an
  // extended 0.
  const auto needs_placement = [&](std::size_t i) {
    return call.args[i] != ssa::undef || needs_extension(params[i].type, layout);
  };
  const auto needs_store = [&](std::size_t i) { return !locations.arguments[i].reg && needs_placement(i); };
  const auto store_argument = [&](std::size_t i, ralloc::RegisterID reg) {
    place(STW, reg, stack_location(locations.arguments[i].stack_offset));
  };
  // Store stack arguments already in registers first, since the loads below overwrite A or X.
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (const ralloc::RegisterID reg = location_of(call.args[i]).reg; reg && needs_store(i)) store_argument(i, reg);

  // Keep a first argument in A by loading the stack arguments into X, unless the code before CALL reloads A anyway.
  const ralloc::RegisterID work = first_argument_reg == register_a && !uses_a_before_call ? register_x : register_a;
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (needs_store(i) && !is_byval(params[i]) && !location_of(call.args[i]).reg) {
      const u32 size = promoted_size(params[i].type, layout);
      if (size <= word_bytes) {
        load(call.args[i], work);
        store_argument(i, work);
      } else {
        place_word_stores(call.args[i], size, stack_location(locations.arguments[i].stack_offset), work);
      }
    }
  for (std::size_t i = 0; i < call.args.size(); ++i)
    if (is_byval(params[i]) && call.args[i] != ssa::undef) {
      const u32 size = _info.module.types.at(params[i].aggregate.value).layout.size;
      place_byval_copy(call.args[i], size, locations.arguments[i].stack_offset);
    }
  if (result_in_memory) {
    // A record's temporary holds the address of the result, but a wide scalar's slot holds the result itself.
    if (discards_result) place_stack_address(stack_location(locations.stack_bytes));
    else if (result_type) load(ins.to, register_a);
    else place_stack_address(slot_location(ins.to.tmp_id()));
    // locate_arguments() reserves stack offset 0 for the hidden pointer.
    place(STW, register_a, stack_location());
  }
  if (is_indirect) {
    // Copy SP to X before loading the first argument, since the copy overwrites A.
    place(MOVSPA);
    const ValueLocation scratch = stack_location(scratch_offset);
    place(STW, register_a, scratch);
    place(LDW, register_x, scratch);
  }
  if (reload_reg) place(LDW, register_a, saved_argument);
  else if (arrives_in_a && needs_placement(0)) load(call.args[0], register_a);

  // X holds SP, so CALL indexed by X jumps to the address in the pointer's stack word.
  if (is_indirect) place(CALL, pep::AddrMode::X, with_offset(saved_callee.operand, _pushed));
  else place(CALL, callee);
  drop_bytes(reserved_bytes);
  if (ins.to && !result_in_memory) {
    const ssa::TmpID to = ins.to.tmp_id();
    if (const ralloc::RegisterID reg = _registers[to.value]) copy_register(register_a, reg);
    else if (is_read(to) && ssa::size_of(ins.cls) <= word_bytes) store_to_slot(register_a, to);
    else if (is_read(to)) {
      // A 4-byte result arrives with its low word in A and its high word in X.
      place_word(STW, register_a, ins.to, 0);
      place_word(STW, register_x, ins.to, 1);
    }
  }
  if (x_pushed) restore(register_x, site);
  if (a_pushed) restore(register_a, site);
}

void InstructionSelector::place_byval_copy(ssa::Ref argument, u32 size, u32 stack_offset) {
  ValueLocation from = location_of(argument);
  // select_call() stored a register-held address at the stack offset, so read it there. The copy loop overwrites that
  // word last.
  if (from.reg) from = stack_location(stack_offset);
  const ValueLocation to{{}, pep::AddrMode::S, stack_location(stack_offset).operand, true};
  if (can_copy_by_pieces(from, to, size)) place_copy_by_pieces(from, to, size, register_a);
  else place_copy_loop(from, to, size);
}

void InstructionSelector::place_result_copy(ssa::Ref address) {
  const u32 size = _info.module.types.at(_info.fn.signature.result.aggregate.value).layout.size;
  const ValueLocation source = location_of(address);
  if (source.reg) push(source.reg);
  place_copy_loop(source.reg ? stack_location() : source, hidden_pointer_location(), size);
  if (source.reg) drop_word();
}

ValueLocation InstructionSelector::hidden_pointer_location() const {
  return {{}, pep::AddrMode::S, word_immediate(_info.frame.size + return_address_bytes)};
}

void InstructionSelector::place_return_value(ssa::Ref value) {
  const ssa::Signature &signature = _info.fn.signature;
  if (signature.result.aggregate) return place_result_copy(value);

  const u32 size = promoted_size(signature.result.type, _info.module.layout);
  if (returns_in_memory(signature, _info.module.layout)) {
    // No mode addresses memory through A, so hold the hidden pointer in X.
    place(LDW, register_x, hidden_pointer_location());
    place_word_stores(value, size, memory_location({register_x}), register_a);
  } else if (size > word_bytes) {
    place_word(LDW, register_x, value, 1);
    place_word(LDW, register_a, value, 0);
  } else load(value, register_a);
}

} // namespace pepp::tc::backend::pep10
