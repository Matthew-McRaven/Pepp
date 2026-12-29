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
#include <fmt/format.h>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/symbol/entry.hpp"

namespace pepp::tc::backend::pep10::detail {

namespace {
// Returns the branch taken after CPWr if the predicate holds. Callers must pass eq, ne or a signed predicate.
pep::SharedOpBehavior branch_behavior(tac::Predicate predicate) {
  using enum tac::Predicate;
  switch (predicate) {
  case Eq: return BREQ;
  case Ne: return BRNE;
  case Slt: return BRLT;
  case Sle: return BRLE;
  case Sgt: return BRGT;
  case Sge: return BRGE;
  default: throw std::logic_error("InstructionSelector: no branch tests the predicate alone");
  }
}

bool is_unsigned(tac::Predicate predicate) {
  using enum tac::Predicate;
  return predicate == Uge || predicate == Ugt || predicate == Ule || predicate == Ult;
}

// uge and ult test only C.
bool tests_carry(tac::Predicate predicate) {
  return predicate == tac::Predicate::Uge || predicate == tac::Predicate::Ult;
}

// How to move the result of a comparison from N, Z and C into C alone.
struct FlagsToCarry {
  // The flags ORed into C.
  u8 mask = 0;
  // True to invert the copy of C in A before testing for a nonzero A.
  bool inverts_carry = false;
  // uge to branch if C is set, or ult if C is clear.
  tac::Predicate predicate = tac::Predicate::None;
};

FlagsToCarry flags_to_carry(tac::Predicate predicate) {
  using enum tac::Predicate;
  using pep::uarch::csr_mask;
  using pep::uarch::StatusPosition;
  constexpr u8 n = csr_mask(StatusPosition::N), z = csr_mask(StatusPosition::Z), c = csr_mask(StatusPosition::C);
  switch (predicate) {
  case Slt: return {.mask = n, .predicate = Uge};
  case Sge: return {.mask = n, .predicate = Ult};
  case Sle: return {.mask = n | z, .predicate = Uge};
  case Sgt: return {.mask = n | z, .predicate = Ult};
  case Eq: return {.mask = z, .predicate = Uge};
  case Ne: return {.mask = z, .predicate = Ult};
  case Ule: return {.mask = z | c, .inverts_carry = true, .predicate = Uge};
  case Ugt: return {.mask = z | c, .inverts_carry = true, .predicate = Ult};
  default: throw std::logic_error("InstructionSelector: C already holds the result of the predicate");
  }
}

tac::ValueClass compared_class(const tac::Operation &comparison) {
  const auto cls = tac::value_class(comparison.type());
  if (!cls || !tac::is_integer(*cls)) unsupported("a comparison of a type other than a 16-, 32- or 64-bit integer");
  return *cls;
}

// 65535 and -1 are the same word.
i16 case_word(i64 value) { return static_cast<i16>(value); }

// Leaves in X the byte offset of the value's table entry, or branches to the label for a value outside the cases'
// range. Callers must pass the range's lowest value and its size.
void append_jump_table_header(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Ref value, i16 low, u32 size,
                              core::symbol::Entry *outside) {
  load(vrm, builder, value, register_x);
  if (low != 0) builder.append_instruction(SUB, register_x, immediate_location(low));
  builder.append_instruction(CPW, register_x, pep::AddrMode::I, word_immediate(size));
  // The comparison is unsigned, so BRC also takes a value below the lowest case, which wraps to a large number.
  builder.append_branch(BRC, outside);
  builder.append_instruction(ASL, register_x);
}

// A value in the range without a case gets the default's address.
void append_jump_table(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Terminator &terminator,
                       core::symbol::Entry *table, i16 low, u32 size) {
  std::vector<core::symbol::Entry *> entries(size, builder.block_label(*terminator.successors[0].block));
  for (std::size_t i = 0; i < terminator.case_values.size(); ++i)
    entries[case_word(terminator.case_values[i]) - low] = builder.block_label(*terminator.successors[i + 1].block);
  builder.append_label(table);
  for (core::symbol::Entry *entry : entries) builder.append_address(entry);
}

// Branches through a table of target addresses, indexed by the value.
void select_switch(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Terminator &terminator,
                   tac::ProgramPoint point) {
  // The verifier accepts only a temporary as the operand of a switch.
  if (!terminator.arg.is_tmp())
    throw std::logic_error("InstructionSelector: a switch on an operand other than a temporary");
  else if (tac::is_wide(vrm.info().fn.tmps[terminator.arg.index].cls)) unsupported("a switch on a wide value");
  else if (terminator.case_values.empty()) unsupported("a switch without cases");
  const auto [low, high] = std::ranges::minmax(terminator.case_values | std::views::transform(case_word));
  const u32 size = high - low + 1;
  // X holds twice the index.
  if (size > u32{1} << (word_bits - 1)) unsupported("a jump table of over 32768 entries");
  core::symbol::Entry *table = builder.next_local_label(),
                      *default_label = builder.block_label(*terminator.successors[0].block);
  const ValueLocation entry = indexed_memory_location(label_location(table));

  // Indexing the table overwrites X. If a target reads X, save X, store the target's address in a word above the saved
  // X, pop X and RET to the target.
  if (vrm.is_register_used(register_x, point)) {
    builder.reserve_bytes(2 * word_bytes);
    builder.append_instruction(STW, register_x, builder.stack_location());
    core::symbol::Entry *outside = builder.next_local_label(), *chosen = builder.next_local_label();
    append_jump_table_header(vrm, builder, terminator.arg, low, size, outside);
    builder.append_instruction(LDW, register_x, entry);
    builder.append_branch(BR, chosen);
    builder.append_label(outside);
    builder.append_instruction(LDW, register_x, label_location(default_label));
    builder.append_label(chosen);
    builder.append_instruction(STW, register_x, builder.stack_location(word_bytes));
    builder.pop(register_x);
    builder.return_to_pushed_address();
  } else {
    append_jump_table_header(vrm, builder, terminator.arg, low, size, default_label);
    builder.append_instruction(BR, entry);
  }
  append_jump_table(vrm, builder, terminator, table, low, size);
}

// Moves the predicate's result into C, overwriting A, and returns uge (true if C is set) or ult (true if C is clear).
// Appends nothing for uge or ult.
tac::Predicate append_flags_to_carry(MachineIRBuilder &builder, tac::Predicate predicate) {
  if (tests_carry(predicate)) return predicate;
  const FlagsToCarry move = flags_to_carry(predicate);
  builder.append_instruction(MOVFLGA);
  builder.append_instruction(AND, register_a, pep::AddrMode::I, word_immediate(move.mask));
  if (move.inverts_carry) {
    const u8 c = pep::uarch::csr_mask(pep::uarch::StatusPosition::C);
    builder.append_instruction(XOR, register_a, pep::AddrMode::I, word_immediate(c));
  }
  // Sets C if A is nonzero.
  builder.append_instruction(CPW, register_a, pep::AddrMode::I, word_immediate(1));
  return move.predicate;
}

// Pops any pushed register, first moving a result in N or Z to C. Returns the predicate to test afterward.
tac::Predicate pop_after_comparison(MachineIRBuilder &builder, tac::Predicate predicate,
                                    const ScratchRegister &scratch) {
  if (!scratch.pushed) return predicate;

  // Popping A overwrites N and Z but preserves C, so a predicate that tests N or Z must move to C first.
  predicate = append_flags_to_carry(builder, predicate);
  builder.pop(scratch.reg);
  return predicate;
}

// Like select_comparison(), but only for i32 or i64 operands.
tac::Predicate select_wide_comparison(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::ValueClass cls,
                                      tac::Predicate predicate, tac::Ref left, tac::Ref right,
                                      tac::ProgramPoint point) {
  using enum tac::Predicate;
  // Swap the operands of ugt, ule, sgt and sle, since each tests two flags while its swapped predicate tests one.
  if (predicate == Ugt || predicate == Ule || predicate == Sgt || predicate == Sle) {
    std::swap(left, right);
    predicate = tac::swapped_predicate(predicate);
  }

  const ScratchRegister scratch = scavenge_register(vrm, builder, point);
  const u32 words = tac::size_of(cls) / word_bytes;
  const auto is_zero_word = [&](u32 word) { return is_zero(vrm.word_location(right, word)); };
  const bool right_is_zero = std::ranges::all_of(std::views::iota(0u, words), is_zero_word);
  const bool is_equality = tac::is_equality(predicate);
  const bool is_signed = !is_equality && !is_unsigned(predicate);
  if (right_is_zero && is_equality) {
    // Set Z only if every word is 0.
    builder.append_instruction(LDW, scratch.reg, vrm.word_location(left, 0));
    for (u32 word = 1; word < words; ++word) builder.append_instruction(OR, scratch.reg, vrm.word_location(left, word));
  } else if (right_is_zero && is_signed)
    builder.append_instruction(LDW, scratch.reg, vrm.word_location(left, words - 1));
  else {
    // Stop at the first words that differ, from the most significant down, since they decide the result. Only the most
    // significant words have a sign, so for a signed predicate, move a lower word's borrow into N.
    core::symbol::Entry *done = builder.next_local_label(),
                        *lower_differs = is_signed ? builder.next_local_label() : done;
    for (u32 word = words; word-- > 0;) {
      builder.append_instruction(LDW, scratch.reg, vrm.word_location(left, word));
      builder.append_instruction(CPW, scratch.reg, vrm.word_location(right, word));
      if (word != 0) builder.append_branch(BRNE, word + 1 == words ? done : lower_differs);
    }
    if (is_signed) {
      // C is clear after a borrow, so rotate it into bit 15 and invert it into N.
      builder.append_label(lower_differs);
      builder.append_instruction(ROR, scratch.reg);
      builder.append_instruction(NOT, scratch.reg);
    }
    builder.append_label(done);
  }
  return pop_after_comparison(builder, predicate, scratch);
}

// Returns the predicate to test, which may differ from the one passed. Callers must pass an integer class.
tac::Predicate select_comparison(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::ValueClass cls,
                                 tac::Predicate predicate, tac::Ref left, tac::Ref right, tac::ProgramPoint point) {
  if (cls != tac::ValueClass::I16) return select_wide_comparison(vrm, builder, cls, predicate, left, right, point);

  // Given a slot address and a register, put the address on the left, since the register is cheaper to push. Otherwise
  // put a lone register on the left, to skip its load. With both or neither in registers, swap the operands of ugt and
  // ule, since the swapped predicates test only C.
  const bool tests_z_and_c = predicate == tac::Predicate::Ugt || predicate == tac::Predicate::Ule;
  ValueLocation from_left = vrm.location_of(left), from_right = vrm.location_of(right);
  bool swaps = tests_z_and_c;
  if (from_left.reg) swaps = from_right.slot_address || (from_right.reg && tests_z_and_c);
  else if (from_right.reg) swaps = !from_left.slot_address;
  if (swaps) {
    std::swap(left, right);
    std::swap(from_left, from_right);
    predicate = tac::swapped_predicate(predicate);
  }

  // CPWr only reads its register, so compare in the left operand's register even if its value stays live.
  const ScratchRegister scratch = register_for_value(vrm, builder, vrm.location_of(left), point);
  // CPWr reads its right operand only as an immediate or from memory, so push a register or a slot address.
  const bool right_pushed = from_right.reg || from_right.slot_address;
  if (from_right.slot_address) {
    load(vrm, builder, right, scratch.reg);
    builder.push(scratch.reg);
  } else if (from_right.reg) builder.push(from_right.reg);
  load(vrm, builder, left, scratch.reg);

  // A signed predicate, eq or ne tests only N and Z, and LDWr sets both as CPWr with 0 would.
  const bool loaded = !from_left.reg && !from_left.slot_address;
  if (!loaded || !is_zero(from_right) || is_unsigned(predicate))
    builder.append_instruction(CPW, scratch.reg, right_pushed ? builder.stack_location() : from_right);
  // ADDSP keeps the flags.
  if (right_pushed) builder.drop_word();
  return pop_after_comparison(builder, predicate, scratch);
}

// Appends nothing if the target is the next block.
void append_jump(MachineIRBuilder &builder, const tac::Block &target, const tac::Block *next) {
  if (&target != next) builder.append_branch(BR, target);
}

// Callers must pass the block placed next, or null after the last one.
void append_branches(const VirtRegMap &vrm, MachineIRBuilder &builder, tac::Predicate predicate,
                     const tac::Block &if_true, const tac::Block &if_false, const tac::Block *next) {
  using enum tac::Predicate;
  // BRC, the only branch on C, is taken if C is set (i.e., on uge).
  switch (predicate) {
  case Uge: builder.append_branch(BRC, if_true); return append_jump(builder, if_false, next);
  case Ult: builder.append_branch(BRC, if_false); return append_jump(builder, if_true, next);
  case Ugt:
    builder.append_branch(BREQ, if_false);
    builder.append_branch(BRC, if_true);
    return append_jump(builder, if_false, next);
  case Ule:
    builder.append_branch(BREQ, if_true);
    builder.append_branch(BRC, if_false);
    return append_jump(builder, if_true, next);
  default: break;
  }
  // The inverse of each remaining predicate has a branch too, so either target can be the fall-through. If neither is
  // next, branch to the target that runs more often first, since only the other one then needs the BR.
  const auto weight = [&](const tac::Block &block) { return vrm.info().loops.loop_weight(&block); };
  if (&if_true == next || (&if_false != next && weight(if_false) > weight(if_true))) {
    builder.append_branch(branch_behavior(tac::inverse_predicate(predicate).value()), if_false);
    append_jump(builder, if_true, next);
  } else {
    builder.append_branch(branch_behavior(predicate), if_true);
    append_jump(builder, if_false, next);
  }
}
} // namespace

void select_cmp(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Ins &ins, tac::ProgramPoint point) {
  const tac::TmpID to = ins.to.tmp_id();
  tac::Predicate predicate =
      select_comparison(vrm, builder, compared_class(ins.op), ins.op.predicate(), ins.args[0], ins.args[1], point);
  // scratch_register() may push A, which keeps the flags.
  const ScratchRegister scratch = scratch_register(vrm, builder, ins, point);
  // append_flags_to_carry() overwrites A, so push a value held there. The pop keeps C.
  const bool a_pushed = !tests_carry(predicate) && scratch.reg != register_a && vrm.is_register_used(register_a, point);
  if (a_pushed) builder.push(register_a);
  predicate = append_flags_to_carry(builder, predicate);
  if (a_pushed) builder.pop(register_a);
  // Rotate C into a zeroed register, and flip the 0 or 1 for ult, which holds if C is clear.
  builder.append_instruction(LDW, scratch.reg, pep::AddrMode::I, word_immediate(0));
  builder.append_instruction(ROL, scratch.reg);
  if (predicate == tac::Predicate::Ult)
    builder.append_instruction(XOR, scratch.reg, pep::AddrMode::I, word_immediate(1));
  if (!vrm.assigned_register(to)) builder.append_instruction(STW, scratch.reg, vrm.slot_location(to));
  if (scratch.pushed) builder.pop(scratch.reg);
}

void select_terminator(const VirtRegMap &vrm, MachineIRBuilder &builder, const tac::Terminator &terminator,
                       tac::ProgramPoint point, const tac::Block *next) {
  const tac::Function &fn = vrm.info().fn;
  switch (terminator.op) {
  case tac::TerminatorOp::Ret:
    // Any word will do for an undef result that needs no extension.
    if (terminator.arg &&
        (terminator.arg != tac::undef || needs_extension(fn.signature.result.type, vrm.info().module.layout)))
      append_return_value(vrm, builder, terminator.arg);
    if (vrm.frame_size() != 0) builder.append_instruction(ADDSP, pep::AddrMode::I, word_immediate(vrm.frame_size()));
    return builder.append_instruction(RET);
  case tac::TerminatorOp::Jump: return append_jump(builder, *terminator.successors[0].block, next);
  case tac::TerminatorOp::Brif: {
    const tac::Block &if_true = *terminator.successors[0].block, &if_false = *terminator.successors[1].block;
    tac::Predicate predicate = tac::Predicate::Ne;
    tac::ValueClass cls = tac::ValueClass::I16;
    if (terminator.has_comparison()) {
      cls = compared_class(terminator.comparison);
      predicate = terminator.comparison.predicate();
    } else if (const auto constant = tac::integer_constant(fn, terminator.arg)) {
      // A constant condition may exceed a word (e.g., 65536), so test all of its bits.
      return append_jump(builder, *constant != 0 ? if_true : if_false, next);
    } else if (terminator.arg.is_tmp()) cls = fn.tmps[terminator.arg.index].cls;
    const tac::Ref right = terminator.has_comparison() ? terminator.rhs : tac::zero_con;
    return append_branches(vrm, builder, select_comparison(vrm, builder, cls, predicate, terminator.arg, right, point),
                           if_true, if_false, next);
  }
  case tac::TerminatorOp::Switch: return select_switch(vrm, builder, terminator, point);
  default: unsupported(fmt::format("the terminator {}", tac::terminator_info(terminator.op).name));
  }
}

} // namespace pepp::tc::backend::pep10::detail
