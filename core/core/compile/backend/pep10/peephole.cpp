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
#include "core/compile/backend/pep10/peephole.hpp"
#include <algorithm>
#include <string_view>
#include <variant>
#include <vector>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/peephole/peephole_optimizer.hpp"
#include "core/langs/asmb_pep/pep_control_flow.hpp"

namespace pepp::tc::backend::pep10 {
namespace {

pep::Operation operation_of(const PepInstructionLine &line) {
  const PepInstruction &instruction = line.instruction;
  return {.opcode = instruction.row->behavior, .addr_mode = instruction.mode, .target = instruction.row->target};
}

struct Pep10Target : PepControlFlow {
  using RegisterMask = u8;
  static u8 opcode(const MachineIR &line) {
    const Line *instruction_line = as_instruction<PepControlFlow>(line);
    if (!instruction_line) return 0;
    const PepInstruction &instruction = instruction_line->instruction;
    if (instruction.is_volatile || control_flow(*instruction_line).jump_table) return 0;
    else return pep::encode(*instruction.row, instruction.mode);
  }
  // A callee may read its first argument from A. A caller may read a result from A and X.
  static u8 registers_read(const Line &line) {
    using enum pep::SharedOpBehavior;
    const pep::SharedOpBehavior behavior = line.instruction.row->behavior;
    const u8 ret = pep::registers_read(operation_of(line));
    if (behavior == CALL) return ret | pep::mask_of(pep::Register::A);
    else if (behavior == RET) return ret | pep::mask_of(pep::Register::A) | pep::mask_of(pep::Register::X);
    else return ret;
  }
  // A callee may overwrite A, X and the flags.
  static u8 registers_written(const Line &line) {
    if (line.instruction.row->behavior == pep::SharedOpBehavior::CALL) return pep::all_bits;
    else return pep::registers_written(operation_of(line));
  }
};
static_assert(PeepholeTarget<Pep10Target>);

// Returns the instruction specifier of the mnemonic in immediate mode.
consteval u8 immediate_opcode(std::string_view mnemonic) {
  return pep::encode(*pep::row_of(pep::pep10::instructions, mnemonic), pep::AddrMode::I);
}
constexpr u8 add_sp = immediate_opcode("ADDSP"), sub_sp = immediate_opcode("SUBSP");

// Combines two stack adjustments into one, or deletes both if they cancel.
std::vector<PeepholeEdit<Pep10Target>> combine_stack_adjustments(const PeepholeMatch<Pep10Target> &match,
                                                                 AsmbContext &ctx) {
  const PepInstruction &first = match.lines[0]->instruction, &second = match.lines[1]->instruction;
  const auto *first_value = std::get_if<Immediate>(&first.operand),
             *second_value = std::get_if<Immediate>(&second.operand);
  if (!first_value || !second_value) return {};
  const u16 first_size = static_cast<u16>(first_value->value), second_size = static_cast<u16>(second_value->value);
  const u16 size =
      static_cast<u16>(first.row == second.row ? first_size + second_size
                                               : std::max(first_size, second_size) - std::min(first_size, second_size));
  if (size == 0) return {{.index = 0}, {.index = 1}};
  PepInstruction combined = first_size >= second_size ? first : second;
  combined.operand = Immediate{.value = size, .size = word_bytes};
  return {{.index = 0, .replacement = ctx.make_line<PepInstructionLine>(combined)}, {.index = 1}};
}

// Returns each opcode sequence with a store between two equal immediate loads. Their operands may differ.
std::vector<std::vector<u8>> redundant_load_sequences() {
  constexpr u8 loads[] = {immediate_opcode("LDWA"), immediate_opcode("LDWX"), immediate_opcode("LDBA"),
                          immediate_opcode("LDBX")};
  std::vector<std::vector<u8>> ret;
  for (std::size_t opcode = 0; opcode < pep::pep10::opcode_plane.size(); ++opcode)
    if (pep::is_store(pep::pep10::opcode_plane[opcode].opcode))
      for (const u8 load : loads) ret.push_back({load, static_cast<u8>(opcode), load});
  return ret;
}

// A store writes only memory, so the register and flags still hold the first load's result.
std::vector<PeepholeEdit<Pep10Target>> remove_redundant_load(const PeepholeMatch<Pep10Target> &match, AsmbContext &) {
  if (match.lines[0]->instruction.operand != match.lines[2]->instruction.operand) return {};
  else return {{.index = 2}};
}
} // namespace

void run_peephole(MachineFunction &function, AsmbContext &ctx) {
  static const PeepholeOptimizer<Pep10Target> optimizer({
      {"combine-stack-adjustments",
       {{add_sp, add_sp}, {add_sp, sub_sp}, {sub_sp, add_sp}, {sub_sp, sub_sp}},
       combine_stack_adjustments},
      {"remove-redundant-load", redundant_load_sequences(), remove_redundant_load},
  });
  optimizer.run(function, ctx);
}

} // namespace pepp::tc::backend::pep10
