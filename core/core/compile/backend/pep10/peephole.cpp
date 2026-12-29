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
#include <variant>
#include <vector>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/target.hpp"
#include "core/compile/peephole/peephole_optimizer.hpp"
#include "core/langs/asmb_pep/pep_control_flow.hpp"

namespace pepp::tc::backend::pep10 {
namespace {

static_assert(PeepholeTarget<Pep10Target>);

using enum pep::SharedOpBehavior;

consteval u8 opcode_of(pep::SharedOpBehavior behavior, pep::Register target, pep::AddrMode mode) {
  return pep::encode(*pep::pep10::row_of(behavior, target), mode);
}
consteval u8 immediate_opcode(pep::SharedOpBehavior behavior, pep::Register target = pep::Register::INVALID) {
  return opcode_of(behavior, target, pep::AddrMode::I);
}
constexpr u8 add_sp = immediate_opcode(ADDSP), sub_sp = immediate_opcode(SUBSP), br = immediate_opcode(BR);

// Combines two stack adjustments into one, or deletes both if they cancel, after GCC's csa pass (combine-stack-adj.cc).
std::vector<PeepholeEdit<Pep10Target>> combine_stack_adjustments(const PeepholeMatch<Pep10Target> &match,
                                                                 asmb::Context &ctx) {
  const asmb_pep::Instruction &first = match.lines[0]->instruction, &second = match.lines[1]->instruction;
  const auto *first_value = std::get_if<asmb::Immediate>(&first.operand),
             *second_value = std::get_if<asmb::Immediate>(&second.operand);
  if (!first_value || !second_value) return {};
  const u16 first_size = static_cast<u16>(first_value->value), second_size = static_cast<u16>(second_value->value);
  const u16 size =
      static_cast<u16>(first.row == second.row ? first_size + second_size
                                               : std::max(first_size, second_size) - std::min(first_size, second_size));
  if (size == 0) return {{.index = 0}, {.index = 1}};
  asmb_pep::Instruction combined = first_size >= second_size ? first : second;
  combined.operand = asmb::Immediate{.value = size, .size = word_bytes};
  return {{.index = 0, .replacement = ctx.make_line<asmb_pep::InstructionLine>(combined)}, {.index = 1}};
}

// Returns each sequence of an operation writing N, Z and a register, then a compare of that register.
std::vector<std::vector<u8>> redundant_compare_sequences() {
  constexpr u8 compares[] = {immediate_opcode(CPW, pep::Register::A), immediate_opcode(CPW, pep::Register::X)};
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

// Deletes a compare with 0, after GCC's cmpelim pass (compare-elim.cc). The first line already sets the compare's N and
// Z, so only V and C change.
std::vector<PeepholeEdit<Pep10Target>> remove_redundant_compare(const PeepholeMatch<Pep10Target> &match,
                                                                asmb::Context &) {
  constexpr u8 vc_bits = pep::mask_of(pep::StatusBit::V) | pep::mask_of(pep::StatusBit::C);
  if (!is_zero(match.lines[1]->instruction.operand) || !match.is_dead(vc_bits)) return {};
  else return {{.index = 1}};
}

// Omits STWX and STBX, since folding drops the sum they store.
std::vector<std::vector<u8>> indexed_access_sequences() {
  using enum pep::AddrMode;
  constexpr u8 additions[] = {opcode_of(ADD, pep::Register::X, I), opcode_of(ADD, pep::Register::X, S)};
  constexpr u8 accesses[] = {opcode_of(LDW, pep::Register::A, X), opcode_of(LDB, pep::Register::A, X),
                             opcode_of(LDW, pep::Register::X, X), opcode_of(LDB, pep::Register::X, X),
                             opcode_of(STW, pep::Register::A, X), opcode_of(STB, pep::Register::A, X)};
  std::vector<std::vector<u8>> ret;
  for (const u8 addition : additions)
    for (const u8 access : accesses) ret.push_back({addition, access});
  return ret;
}

// Modes x and sfx add X to an address modulo 2^16, like ADDX.
std::vector<PeepholeEdit<Pep10Target>> fold_into_addr_mode(const PeepholeMatch<Pep10Target> &match,
                                                           asmb::Context &ctx) {
  const asmb_pep::InstructionLine &addition = *match.lines[0], &access = *match.lines[1];
  const u8 addx_only_bits =
      static_cast<u8>(Pep10Target::registers_written(addition) & ~Pep10Target::registers_written(access));
  if (!is_zero(access.instruction.operand) || !match.is_dead(addx_only_bits)) return {};
  asmb_pep::Instruction folded = access.instruction;
  folded.operand = addition.instruction.operand;
  folded.mode = pep::indexed_memory_modes[static_cast<u8>(addition.instruction.mode)];
  return {{.index = 0}, {.index = 1, .replacement = ctx.make_line<asmb_pep::InstructionLine>(folded)}};
}

// Returns a one-opcode sequence for each branch in immediate mode.
std::vector<std::vector<u8>> branch_sequences() {
  std::vector<std::vector<u8>> ret;
  for (std::size_t opcode = 0; opcode < pep::pep10::opcode_plane.size(); ++opcode) {
    const pep::Operation operation = pep::pep10::opcode_plane[opcode];
    if (operation.addr_mode == pep::AddrMode::I && is_branch(asmb_pep::control_flow_of(operation.behavior)))
      ret.push_back({static_cast<u8>(opcode)});
  }
  return ret;
}

// Deletes a branch to the next instruction.
std::vector<PeepholeEdit<Pep10Target>> remove_redundant_jump(const PeepholeMatch<Pep10Target> &match, asmb::Context &) {
  if (!match.target_instruction || match.target_instruction != match.next_instruction) return {};
  else return {{.index = 0}};
}

// Matches only BR, since Pep/10 has no conditional RET.
std::vector<PeepholeEdit<Pep10Target>> replace_jump_to_return(const PeepholeMatch<Pep10Target> &match,
                                                              asmb::Context &ctx) {
  const asmb_pep::InstructionLine *target = match.target_instruction;
  if (!target || target->instruction.row->behavior != pep::SharedOpBehavior::RET) return {};
  else return {{.index = 0, .replacement = ctx.make_line<asmb_pep::InstructionLine>(target->instruction)}};
}

// Points a branch to a BR at the BR's own target.
std::vector<PeepholeEdit<Pep10Target>> follow_jump(const PeepholeMatch<Pep10Target> &match, asmb::Context &ctx) {
  const asmb_pep::InstructionLine *target = match.target_instruction;
  if (!target || target->instruction.row->behavior != pep::SharedOpBehavior::BR) return {};
  const auto *label = Pep10Target::control_flow(*target).branch_target;
  // Rewriting a BR to itself would repeat until the depth limit.
  if (!label || label == Pep10Target::control_flow(*match.lines[0]).branch_target) return {};
  asmb_pep::Instruction retargeted = match.lines[0]->instruction;
  retargeted.operand = target->instruction.operand;
  return {{.index = 0, .replacement = ctx.make_line<asmb_pep::InstructionLine>(retargeted)}};
}
} // namespace

void run_peephole(MachineFunction &function, asmb::Context &ctx) {
  static const PeepholeOptimizer<Pep10Target> optimizer({
      {"combine-stack-adjustments",
       {{add_sp, add_sp}, {add_sp, sub_sp}, {sub_sp, add_sp}, {sub_sp, sub_sp}},
       combine_stack_adjustments},
      {"remove-redundant-compare", redundant_compare_sequences(), remove_redundant_compare},
      {"fold-into-addr-mode", indexed_access_sequences(), fold_into_addr_mode},
      {"remove-redundant-jump", branch_sequences(), remove_redundant_jump},
      {"replace-jump-to-return", {{br}}, replace_jump_to_return},
      {"follow-jump", branch_sequences(), follow_jump},
  });
  optimizer.run(function, ctx);
}

} // namespace pepp::tc::backend::pep10
