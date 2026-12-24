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

consteval u8 opcode_of(std::string_view mnemonic, pep::AddrMode mode) {
  return pep::encode(*pep::row_of(pep::pep10::instructions, mnemonic), mode);
}
consteval u8 immediate_opcode(std::string_view mnemonic) { return opcode_of(mnemonic, pep::AddrMode::I); }
consteval u8 stack_relative_opcode(std::string_view mnemonic) { return opcode_of(mnemonic, pep::AddrMode::S); }
constexpr u8 add_sp = immediate_opcode("ADDSP"), sub_sp = immediate_opcode("SUBSP"), br = immediate_opcode("BR");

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

std::vector<PeepholeEdit<Pep10Target>> promote_load_from_store(const PeepholeMatch<Pep10Target> &match, AsmbContext &) {
  const PepInstruction &store = match.lines[0]->instruction, &load = match.lines[1]->instruction;
  if (store.operand != load.operand || !match.is_dead(pep::nz_bits)) return {};
  else return {{.index = 1}};
}

// Returns each sequence of an operation writing N, Z and a register, then a compare of that register.
std::vector<std::vector<u8>> redundant_compare_sequences() {
  constexpr u8 compares[] = {immediate_opcode("CPWA"), immediate_opcode("CPWX")};
  std::vector<std::vector<u8>> ret;
  for (std::size_t opcode = 0; opcode < pep::pep10::opcode_plane.size(); ++opcode) {
    const pep::Operation operation = pep::pep10::opcode_plane[opcode];
    for (const u8 compare : compares) {
      const pep::Register reg = pep::pep10::opcode_plane[compare].target;
      const u8 required = pep::mask_of(reg) | pep::nz_bits;
      if (operation.target == reg && (pep::registers_written(operation) & required) == required)
        ret.push_back({static_cast<u8>(opcode), compare});
    }
  }
  return ret;
}

bool is_zero(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->value == 0;
}

// The first line already sets the N and Z of a compare with 0, so removing the compare changes only V and C.
std::vector<PeepholeEdit<Pep10Target>> remove_redundant_compare(const PeepholeMatch<Pep10Target> &match,
                                                                AsmbContext &) {
  constexpr u8 vc_bits = pep::mask_of(pep::StatusBit::V) | pep::mask_of(pep::StatusBit::C);
  if (!is_zero(match.lines[1]->instruction.operand) || !match.is_dead(vc_bits)) return {};
  else return {{.index = 1}};
}

// Omits STWX and STBX, since folding drops the sum they store.
std::vector<std::vector<u8>> indexed_access_sequences() {
  constexpr u8 additions[] = {immediate_opcode("ADDX"), stack_relative_opcode("ADDX")};
  using enum pep::AddrMode;
  constexpr u8 accesses[] = {opcode_of("LDWA", X), opcode_of("LDBA", X), opcode_of("LDWX", X),
                             opcode_of("LDBX", X), opcode_of("STWA", X), opcode_of("STBA", X)};
  std::vector<std::vector<u8>> ret;
  for (const u8 addition : additions)
    for (const u8 access : accesses) ret.push_back({addition, access});
  return ret;
}

// Modes x and sfx add X to an address modulo 2^16, like ADDX.
std::vector<PeepholeEdit<Pep10Target>> fold_into_addr_mode(const PeepholeMatch<Pep10Target> &match, AsmbContext &ctx) {
  const PepInstructionLine &addition = *match.lines[0], &access = *match.lines[1];
  const u8 addx_only_bits =
      static_cast<u8>(Pep10Target::registers_written(addition) & ~Pep10Target::registers_written(access));
  if (!is_zero(access.instruction.operand) || !match.is_dead(addx_only_bits)) return {};
  PepInstruction folded = access.instruction;
  folded.operand = addition.instruction.operand;
  folded.mode = addition.instruction.mode == pep::AddrMode::I ? pep::AddrMode::X : pep::AddrMode::SFX;
  return {{.index = 0}, {.index = 1, .replacement = ctx.make_line<PepInstructionLine>(folded)}};
}

// Returns a one-opcode sequence for each branch in immediate mode.
std::vector<std::vector<u8>> branch_sequences() {
  std::vector<std::vector<u8>> ret;
  for (std::size_t opcode = 0; opcode < pep::pep10::opcode_plane.size(); ++opcode) {
    const pep::Operation operation = pep::pep10::opcode_plane[opcode];
    if (operation.addr_mode == pep::AddrMode::I && is_branch(control_flow_of(operation.opcode)))
      ret.push_back({static_cast<u8>(opcode)});
  }
  return ret;
}

// Deletes a branch to the next instruction.
std::vector<PeepholeEdit<Pep10Target>> remove_redundant_jump(const PeepholeMatch<Pep10Target> &match, AsmbContext &) {
  if (!match.target_instruction || match.target_instruction != match.next_instruction) return {};
  else return {{.index = 0}};
}

// Matches only BR, since Pep/10 has no conditional RET.
std::vector<PeepholeEdit<Pep10Target>> replace_jump_to_return(const PeepholeMatch<Pep10Target> &match,
                                                              AsmbContext &ctx) {
  const PepInstructionLine *target = match.target_instruction;
  if (!target || target->instruction.row->behavior != pep::SharedOpBehavior::RET) return {};
  else return {{.index = 0, .replacement = ctx.make_line<PepInstructionLine>(target->instruction)}};
}
} // namespace

void run_peephole(MachineFunction &function, AsmbContext &ctx) {
  static const PeepholeOptimizer<Pep10Target> optimizer({
      {"combine-stack-adjustments",
       {{add_sp, add_sp}, {add_sp, sub_sp}, {sub_sp, add_sp}, {sub_sp, sub_sp}},
       combine_stack_adjustments},
      {"remove-redundant-load", redundant_load_sequences(), remove_redundant_load},
      // Matches only words in mode s. A byte load clears the register's high byte, and a store through a pointer may
      // overwrite that pointer.
      {"promote-load-from-store",
       {{stack_relative_opcode("STWA"), stack_relative_opcode("LDWA")},
        {stack_relative_opcode("STWX"), stack_relative_opcode("LDWX")}},
       promote_load_from_store},
      {"remove-redundant-compare", redundant_compare_sequences(), remove_redundant_compare},
      {"fold-into-addr-mode", indexed_access_sequences(), fold_into_addr_mode},
      {"remove-redundant-jump", branch_sequences(), remove_redundant_jump},
      {"replace-jump-to-return", {{br}}, replace_jump_to_return},
  });
  optimizer.run(function, ctx);
}

} // namespace pepp::tc::backend::pep10
