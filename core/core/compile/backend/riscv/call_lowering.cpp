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
#include "core/compile/backend/riscv/call_lowering.hpp"
#include <vector>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_tac/builder.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using tac::Ins, tac::Opcode, tac::Ref, tac::ValueClass;

// Copies each entry parameter from its register, or loads it from the caller's frame.
void lower_formal_arguments(tac::Function &fn) {
  const std::vector<ArgumentLocation> locations = locate_arguments(fn.signature);
  tac::Block &entry = *fn.entry();
  std::vector<Ins> copies;
  for (std::size_t i = 0; i < locations.size(); ++i) {
    const auto &[reg, stack_offset] = locations[i];
    const Ref param = Ref::tmp(entry.params[i]);
    if (reg) copies.push_back({Opcode::Copy, ValueClass::I32, param, {reg}});
    else {
      const Ref slot = fn.new_stack_slot({.size = word_bytes, .alignment = word_bytes, .caller_offset = stack_offset});
      copies.push_back({Opcode::Load, ValueClass::I32, param, {slot}});
    }
  }
  entry.params.clear();
  entry.ins.insert(entry.ins.begin(), copies.begin(), copies.end());
}

void lower_call(tac::Function &fn, tac::Builder &builder, const Ins &call) {
  const tac::CallSite site = call_site(fn, call);
  check_word(site.signature.result, "a result");
  const std::vector<ArgumentLocation> locations = locate_arguments(site.signature);
  std::vector<Ins> copies;
  std::vector<Ref> registers;
  std::vector<tac::AbiParam> params;
  for (std::size_t i = 0; i < locations.size(); ++i) {
    const auto &[reg, stack_offset] = locations[i];
    if (reg) {
      copies.push_back({Opcode::Copy, ValueClass::I32, reg, {site.args[i]}});
      registers.push_back(reg);
      params.push_back(site.signature.params[i]);
    } else builder.append_store(word, site.args[i], fn.new_memory_operand(register_ref(ABIReg::sp), stack_offset));
  }
  for (const Ins &copy : copies) builder.append_instruction(copy);
  const tac::Signature signature{params, site.signature.result, site.signature.variadic};
  builder.append_instruction(
      {Opcode::Call, ValueClass::None, {}, {call.args[0], fn.new_call_site({registers, signature})}});
  if (call.to) builder.append_instruction({Opcode::Copy, call.cls, call.to, {register_ref(ABIReg::a0)}});
}

void lower_return(tac::Builder &builder, tac::Terminator &terminator) {
  if (terminator.op != tac::TerminatorOp::Ret || !terminator.arg) return;
  const Ref result = register_ref(ABIReg::a0);
  builder.set_current_location(terminator.location);
  builder.append_instruction({Opcode::Copy, ValueClass::I32, result, {terminator.arg}});
  terminator.arg = result;
}
} // namespace

void lower_calls(tac::Function &fn) {
  if (fn.signature.variadic) unsupported("a variadic function definition");
  check_word(fn.signature.result, "a result");
  lower_formal_arguments(fn);
  tac::Builder builder(fn);
  rewrite_instructions(fn, builder, [&](const Ins &ins) {
    if (ins.op.opcode == Opcode::Call) lower_call(fn, builder, ins);
    else builder.append_instruction(ins);
  });
  for (tac::Block *block : fn.blocks) {
    builder.switch_to_block(block);
    lower_return(builder, block->terminator);
  }
}

} // namespace pepp::tc::backend::riscv
