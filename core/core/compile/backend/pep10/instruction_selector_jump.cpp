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
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/symbol/entry.hpp"

namespace pepp::tc::backend::pep10 {

using namespace detail;

namespace {
// Returns the branch taken after CPWr if the predicate holds. Callers must pass eq, ne or a signed predicate.
pep::SharedOpBehavior branch_behavior(ssa::Predicate predicate) {
  using enum ssa::Predicate;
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

// Returns true for an unsigned predicate.
bool is_unsigned(ssa::Predicate predicate) {
  using enum ssa::Predicate;
  return predicate == Uge || predicate == Ugt || predicate == Ule || predicate == Ult;
}

// uge and ult test only C.
bool tests_carry(ssa::Predicate predicate) {
  return predicate == ssa::Predicate::Uge || predicate == ssa::Predicate::Ult;
}

// How to move the result of a comparison from N, Z and C into C alone.
struct FlagsToCarry {
  // The flags ORed into C.
  u8 mask = 0;
  // True to invert the copy of C in A before testing for a nonzero A.
  bool inverts_carry = false;
  // uge to branch if C is set, or ult if C is clear.
  ssa::Predicate predicate = ssa::Predicate::None;
};

// Returns how to move the predicate's result into C.
FlagsToCarry flags_to_carry(ssa::Predicate predicate) {
  using enum ssa::Predicate;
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

// Returns the class of a comparison's operands. Throws std::runtime_error unless they are integers of 16, 32 or 64
// bits.
ssa::ValueClass compared_class(const ssa::Operation &comparison) {
  const auto cls = ssa::value_class(comparison.type());
  if (!cls || !ssa::is_integer(*cls)) unsupported("a comparison of a type other than a 16-, 32- or 64-bit integer");
  return *cls;
}

// Returns true if the location is an immediate 0.
bool is_zero(const ValueLocation &location) {
  const auto *immediate = std::get_if<Immediate>(&location.operand);
  return location.mode == pep::AddrMode::I && immediate && immediate->value == 0;
}

// Returns an immediate location for the label's address.
ValueLocation label_location(core::symbol::Entry *label) {
  return {{}, pep::AddrMode::I, SymbolReference{.target = {.symbol = label}, .size = word_bytes}};
}

// Returns a case value of a switch as an i16, since 65535 and -1 are the same word.
i16 case_word(i64 value) { return static_cast<i16>(value); }
} // namespace

void InstructionSelector::select_cmp(const ssa::Ins &ins, ssa::InsSite site) {
  const ssa::TmpID to = ins.to.tmp_id();
  ssa::Predicate predicate =
      select_comparison(compared_class(ins.op), ins.op.predicate(), ins.args[0], ins.args[1], site);
  // work_register() may push A, which keeps the flags.
  const ScratchRegister work = work_register(ins, site);
  // place_flags_to_carry() overwrites A, so push a value held there. The pop keeps C.
  const bool a_pushed = !tests_carry(predicate) && work.reg != register_a && is_register_used(register_a, site);
  if (a_pushed) push(register_a);
  predicate = place_flags_to_carry(predicate);
  if (a_pushed) pop(register_a);
  // Rotate C into a zeroed register, and flip the 0 or 1 for ult, which holds if C is clear.
  place(LDW, work.reg, pep::AddrMode::I, word_immediate(0));
  place(ROL, work.reg);
  if (predicate == ssa::Predicate::Ult) place(XOR, work.reg, pep::AddrMode::I, word_immediate(1));
  if (!_registers[to.value]) store_to_slot(work.reg, to);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select(const ssa::Jump &jump, ssa::InsSite site) {
  const ssa::Function &fn = _info.fn;
  const u32 next_id = site.block->id + 1;
  const ssa::Block *next = next_id < fn.blocks.size() ? fn.blocks[next_id] : nullptr;
  switch (jump.op) {
  case ssa::JumpOp::Ret:
    // Any word will do for an undef result that needs no extension.
    if (jump.arg && (jump.arg != ssa::undef || needs_extension(fn.signature.result.type, _info.module.layout)))
      place_return_value(jump.arg);
    if (_info.frame.size != 0) place(ADDSP, pep::AddrMode::I, word_immediate(_info.frame.size));
    return place(RET);
  case ssa::JumpOp::Jump: return place_jump(*jump.targets[0].block, next);
  case ssa::JumpOp::Brif: {
    const ssa::Block &if_true = *jump.targets[0].block, &if_false = *jump.targets[1].block;
    ssa::Predicate predicate = ssa::Predicate::Ne;
    ssa::ValueClass cls = ssa::ValueClass::I16;
    if (jump.has_comparison()) {
      cls = compared_class(jump.comparison);
      predicate = jump.comparison.predicate();
    } else if (const auto constant = ssa::integer_constant(fn, jump.arg)) {
      // A constant condition may exceed a word (e.g., 65536), so test all of its bits.
      return place_jump(*constant != 0 ? if_true : if_false, next);
    } else if (jump.arg.is_tmp()) cls = fn.tmps[jump.arg.index].cls;
    const ssa::Ref right = jump.has_comparison() ? jump.rhs : ssa::zero_con;
    return place_branches(select_comparison(cls, predicate, jump.arg, right, site), if_true, if_false, next);
  }
  case ssa::JumpOp::Switch: return select_switch(jump, site);
  default: unsupported(fmt::format("the jump {}", ssa::jump_info(jump.op).name));
  }
}

void InstructionSelector::select_switch(const ssa::Jump &jump, ssa::InsSite site) {
  if (ssa::is_wide(_info.fn.tmps[jump.arg.index].cls)) unsupported("a switch on a wide value");
  else if (jump.case_values.empty()) unsupported("a switch without cases");
  const auto [low, high] = std::ranges::minmax(jump.case_values | std::views::transform(case_word));
  const u32 size = high - low + 1;
  core::symbol::Entry *table = next_local_label(), *default_label = _block_labels[jump.targets[0].block->id];
  const ValueLocation entry = indexed_memory_location(label_location(table));

  // Indexing the table overwrites X. If a target reads X, save X, store the target's address in a word above the saved
  // X, pop X and RET to the target.
  if (is_register_used(register_x, site)) {
    reserve_bytes(2 * word_bytes);
    place(STW, register_x, stack_location());
    core::symbol::Entry *outside = next_local_label(), *chosen = next_local_label();
    place_jump_table_header(jump.arg, low, size, outside);
    place(LDW, register_x, entry);
    place_branch(BR, chosen);
    _streamer.append_label(outside);
    place(LDW, register_x, label_location(default_label));
    _streamer.append_label(chosen);
    place(STW, register_x, stack_location(word_bytes));
    pop(register_x);
    place(RET);
    // RET pops the word that holds the target's address.
    _pushed -= word_bytes;
  } else {
    place_jump_table_header(jump.arg, low, size, default_label);
    place(BR, entry);
  }
  place_jump_table(jump, table, low, size);
}

void InstructionSelector::place_jump_table_header(ssa::Ref value, i16 low, u32 size, core::symbol::Entry *outside) {
  load(value, register_x);
  if (low != 0) place(SUB, register_x, immediate_location(low));
  place(CPW, register_x, pep::AddrMode::I, word_immediate(size));
  // The comparison is unsigned, so BRC also takes a value below the lowest case, which wraps to a large number.
  place_branch(BRC, outside);
  place(ASL, register_x);
}

void InstructionSelector::place_jump_table(const ssa::Jump &jump, core::symbol::Entry *table, i16 low, u32 size) {
  std::vector<core::symbol::Entry *> entries(size, _block_labels[jump.targets[0].block->id]);
  for (std::size_t i = 0; i < jump.case_values.size(); ++i)
    entries[case_word(jump.case_values[i]) - low] = _block_labels[jump.targets[i + 1].block->id];
  _streamer.append_label(table);
  for (core::symbol::Entry *entry : entries)
    _streamer.append_data(DotLiteral::Which::Byte2, label_location(entry).operand);
}

ssa::Predicate InstructionSelector::select_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left,
                                                      ssa::Ref right, ssa::InsSite site) {
  if (cls != ssa::ValueClass::I16) return select_wide_comparison(cls, predicate, left, right, site);

  // Put a slot address on the left if the other operand is in a register, since pushing the register is cheaper than
  // computing and pushing the address. Otherwise put the only operand held in a register on the left, which then needs
  // no load. With both operands in registers or neither, swap ugt and ule, since each tests Z and C while its swapped
  // predicate tests only C.
  const bool tests_z_and_c = predicate == ssa::Predicate::Ugt || predicate == ssa::Predicate::Ule;
  ValueLocation from_left = location_of(left), from_right = location_of(right);
  bool swaps = tests_z_and_c;
  if (from_left.reg) swaps = from_right.is_slot_address || (from_right.reg && tests_z_and_c);
  else if (from_right.reg) swaps = !from_left.is_slot_address;
  if (swaps) {
    std::swap(left, right);
    std::swap(from_left, from_right);
    predicate = ssa::swapped_predicate(predicate);
  }

  // CPWr only reads its register, so compare in the left operand's register even if its value stays live.
  const ScratchRegister work = register_for_value(left, site);
  // CPWr reads its right operand only as an immediate or from memory, so push a register or a slot address.
  const bool right_pushed = from_right.reg || from_right.is_slot_address;
  if (from_right.is_slot_address) {
    load(right, work.reg);
    push(work.reg);
  } else if (from_right.reg) push(from_right.reg);
  load(left, work.reg);

  // A signed predicate, eq or ne tests only N and Z, and LDWr sets both as CPWr with 0 would.
  const bool loaded = !from_left.reg && !from_left.is_slot_address;
  if (!loaded || !is_zero(from_right) || is_unsigned(predicate))
    place(CPW, work.reg, right_pushed ? stack_location() : from_right);
  // ADDSP keeps the flags.
  if (right_pushed) drop_word();
  return pop_after_comparison(predicate, work);
}

ssa::Predicate InstructionSelector::select_wide_comparison(ssa::ValueClass cls, ssa::Predicate predicate, ssa::Ref left,
                                                           ssa::Ref right, ssa::InsSite site) {
  using enum ssa::Predicate;
  // Swap the operands of ugt, ule, sgt and sle, since each tests two flags while its swapped predicate tests one.
  if (predicate == Ugt || predicate == Ule || predicate == Sgt || predicate == Sle) {
    std::swap(left, right);
    predicate = ssa::swapped_predicate(predicate);
  }

  const ScratchRegister work = scavenge_register(site);
  const u32 words = ssa::size_of(cls) / word_bytes;
  const auto is_zero_word = [&](u32 word) { return is_zero(word_location(right, word)); };
  const bool right_is_zero = std::ranges::all_of(std::views::iota(0u, words), is_zero_word);
  const bool is_equality = predicate == Eq || predicate == Ne;
  const bool is_signed = !is_equality && !is_unsigned(predicate);
  if (right_is_zero && is_equality) {
    // Set Z only if every word is 0.
    place_word(LDW, work.reg, left, 0);
    for (u32 word = 1; word < words; ++word) place_word(OR, work.reg, left, word);
  } else if (right_is_zero && is_signed) place_word(LDW, work.reg, left, words - 1);
  else {
    // Stop at the first words that differ, from the most significant down, since they decide the result. Only the most
    // significant words have a sign, so for a signed predicate, move a lower word's borrow into N.
    core::symbol::Entry *done = next_local_label(), *lower_differs = is_signed ? next_local_label() : done;
    for (u32 word = words; word-- > 0;) {
      place_word(LDW, work.reg, left, word);
      place_word(CPW, work.reg, right, word);
      if (word != 0) place_branch(BRNE, word + 1 == words ? done : lower_differs);
    }
    if (is_signed) {
      // C is clear after a borrow, so rotate it into bit 15 and invert it into N.
      _streamer.append_label(lower_differs);
      place(ROR, work.reg);
      place(NOT, work.reg);
    }
    _streamer.append_label(done);
  }
  return pop_after_comparison(predicate, work);
}

ssa::Predicate InstructionSelector::pop_after_comparison(ssa::Predicate predicate, const ScratchRegister &work) {
  if (!work.pushed) return predicate;

  // Popping A overwrites N and Z but preserves C, so a predicate that tests N or Z must move to C first.
  predicate = place_flags_to_carry(predicate);
  pop(work.reg);
  return predicate;
}

ssa::Predicate InstructionSelector::place_flags_to_carry(ssa::Predicate predicate) {
  if (tests_carry(predicate)) return predicate;
  const FlagsToCarry move = flags_to_carry(predicate);
  place(MOVFLGA);
  place(AND, register_a, pep::AddrMode::I, word_immediate(move.mask));
  if (move.inverts_carry) {
    const u8 c = pep::uarch::csr_mask(pep::uarch::StatusPosition::C);
    place(XOR, register_a, pep::AddrMode::I, word_immediate(c));
  }
  // Sets C if A is nonzero.
  place(CPW, register_a, pep::AddrMode::I, word_immediate(1));
  return move.predicate;
}

void InstructionSelector::place_branches(ssa::Predicate predicate, const ssa::Block &if_true,
                                         const ssa::Block &if_false, const ssa::Block *next) {
  using enum ssa::Predicate;
  // BRC, the only branch on C, is taken if C is set (i.e., on uge).
  switch (predicate) {
  case Uge: place_branch(BRC, if_true); return place_jump(if_false, next);
  case Ult: place_branch(BRC, if_false); return place_jump(if_true, next);
  case Ugt:
    place_branch(BREQ, if_false);
    place_branch(BRC, if_true);
    return place_jump(if_false, next);
  case Ule:
    place_branch(BREQ, if_true);
    place_branch(BRC, if_false);
    return place_jump(if_true, next);
  default: break;
  }
  // The inverse of each remaining predicate has a branch too, so either target can be the fall-through.
  if (&if_true == next) place_branch(branch_behavior(ssa::inverse_predicate(predicate).value()), if_false);
  else {
    place_branch(branch_behavior(predicate), if_true);
    place_jump(if_false, next);
  }
}

void InstructionSelector::place_jump(const ssa::Block &target, const ssa::Block *next) {
  if (&target != next) place_branch(BR, target);
}

void InstructionSelector::place_branch(pep::SharedOpBehavior behavior, const ssa::Block &target) {
  place_branch(behavior, _block_labels[target.id]);
}

void InstructionSelector::place_branch(pep::SharedOpBehavior behavior, core::symbol::Entry *label) {
  place(behavior, label_location(label));
}

} // namespace pepp::tc::backend::pep10
