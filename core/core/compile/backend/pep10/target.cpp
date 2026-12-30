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
#include "core/compile/backend/pep10/target.hpp"
#include "core/arch/pepx/isa/pep_opcodes.hpp"

namespace pepp::tc::backend::pep10 {
namespace {

pep::Operation operation_of(const asmb_pep::InstructionLine &line) {
  const asmb_pep::Instruction &instruction = line.instruction;
  return {.behavior = instruction.row->behavior, .addr_mode = instruction.mode, .target = instruction.row->target};
}
} // namespace

u8 Pep10Target::opcode(const MachineIR &line) {
  const Line *instruction_line = as_instruction<PepControlFlow>(line);
  if (!instruction_line) return 0;
  const asmb_pep::Instruction &instruction = instruction_line->instruction;
  if (instruction.is_volatile || control_flow(*instruction_line).jump_table) return 0;
  else return pep::encode(*instruction.row, instruction.mode);
}

u8 Pep10Target::registers_read(const Line &line) {
  using enum pep::SharedOpBehavior;
  const pep::SharedOpBehavior behavior = line.instruction.row->behavior;
  const u8 ret = pep::registers_read(operation_of(line));
  if (behavior == CALL) return ret | pep::mask_of(pep::Register::A);
  else if (behavior == RET) return ret | pep::mask_of(pep::Register::A) | pep::mask_of(pep::Register::X);
  else return ret;
}

u8 Pep10Target::registers_written(const Line &line) {
  if (line.instruction.row->behavior == pep::SharedOpBehavior::CALL) return pep::all_bits;
  else return pep::registers_written(operation_of(line));
}

bool is_predicate_legal(tac::Predicate predicate) { return predicate != tac::Predicate::Ult; }

} // namespace pepp::tc::backend::pep10
