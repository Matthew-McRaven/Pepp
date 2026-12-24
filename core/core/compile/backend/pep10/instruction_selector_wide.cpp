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

#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/backend/pep10/instruction_selector_detail.hpp"
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::backend::pep10 {

using namespace detail;

namespace {
// Above a count of 8, a shift of a pair by 16 minus the count in the opposite direction takes fewer steps.
constexpr bool reverses_pair_shift(u32 count) { return count > 8; }
} // namespace

void InstructionSelector::select_wide_arithmetic(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const bool is_neg = ins.op.op == ssa::Op::Neg;
  const ssa::Op op = is_neg ? ssa::Op::Sub : ins.op.op;
  const ssa::Ref left = is_neg ? ssa::zero_con : ins.args[0], right = is_neg ? ins.args[0] : ins.args[1];

  // Every operand is in a slot or is an immediate, so one register is enough.
  const ScratchRegister work = scavenge_register(point);
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  // The result may share a slot with an operand, so store a word only after the last read of that word. Add and sub
  // pass C to the next word, so code placed between words must keep C.
  for (u32 word = 0; word < words; ++word) {
    const ValueLocation from_left = word_location(left, word), from_right = word_location(right, word);
    const bool is_last = word + 1 == words;
    if (word != 0 && op == ssa::Op::Add) place_add_with_carry(work.reg, from_left, from_right, is_last);
    else if (word != 0 && op == ssa::Op::Sub) place_sub_with_borrow(work.reg, from_left, from_right, is_last);
    else if (op == ssa::Op::And && is_zero(from_right)) place(LDW, work.reg, from_right);
    else {
      place(LDW, work.reg, from_left);
      place(arithmetic_behavior(op), work.reg, from_right);
    }
    place_word(STW, work.reg, ins.to, word);
  }
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::place_add_with_carry(ralloc::RegisterID work, const ValueLocation &left,
                                               const ValueLocation &right, bool is_last) {
  // Rotate C into a zeroed register.
  place(LDW, work, pep::AddrMode::I, word_immediate(0));
  place(ROL, work);
  place(ADD, work, left);
  // If the right word is 0, the register already holds the sum, and C the carry out.
  if (is_zero(right)) return;
  else if (is_last) place(ADD, work, right);
  else {
    // A carry in wraps only a left word of 0xFFFF. The sum then equals the right word, and C is already set.
    core::symbol::Entry *carried = next_local_label(), *done = next_local_label();
    place_branch(BRC, carried);
    place(ADD, work, right);
    place_branch(BR, done);
    _streamer.append_label(carried);
    place(LDW, work, right);
    _streamer.append_label(done);
  }
}

void InstructionSelector::place_sub_with_borrow(ralloc::RegisterID work, const ValueLocation &left,
                                                const ValueLocation &right, bool is_last) {
  place(LDW, work, left);
  core::symbol::Entry *subtract = next_local_label(), *done = nullptr;
  // C is clear after a borrow from the previous word.
  place_branch(BRC, subtract);
  place(SUB, work, pep::AddrMode::I, word_immediate(1));
  if (!is_last) {
    // A borrow in wraps only a left word of 0. The difference then equals the complement of the right word, and C is
    // already clear.
    done = next_local_label();
    place_branch(BRC, subtract);
    place(LDW, work, right);
    place(NOT, work);
    place_branch(BR, done);
  }
  _streamer.append_label(subtract);
  place(SUB, work, right);
  if (done) _streamer.append_label(done);
}

void InstructionSelector::select_wide_access(const ssa::Ins &ins, ssa::ProgramPoint point) {
  const ssa::Ref pointer = ins.args[ssa::address_operand(ins.op.op)];
  const ValueLocation address = location_of(pointer);
  if (is_known_address(address)) {
    const ScratchRegister work = scavenge_register(point);
    place_word_moves(ins, work.reg, memory_location(address));
    if (work.pushed) pop(work.reg);
  } else {
    // No mode indexes by A, so hold the pointer in X and copy each word with A.
    const bool a_pushed = address.reg == register_a || is_register_used(register_a, point);
    const bool x_pushed = address.reg != register_x && is_register_used(register_x, point);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);
    if (address.reg != register_x) place(LDW, register_x, saved_location(address, x_pushed));
    place_word_moves(ins, register_a, indexed_location(pointer).value_or(memory_location({register_x})));
    if (x_pushed) restore(register_x, point);
    if (a_pushed) restore(register_a, point);
  }
}

void InstructionSelector::place_word_moves(const ssa::Ins &ins, ralloc::RegisterID work, const ValueLocation &memory) {
  const u32 size = ssa::load_store_size(ins);
  if (ins.op.op == ssa::Op::Store) return place_word_stores(ins.args[0], size, memory, work);

  for (u32 word = 0; word < size / word_bytes; ++word) {
    const ValueLocation piece = with_offset(memory, word_offset(size, word));
    if (is_read(ins.to.tmp_id())) place_move(work, piece, word_location(ins.to, word), word_bytes);
    else place(LDW, work, piece);
  }
  // The loop leaves the highest loaded word in the register, where place_high_words() expects it.
  if (is_read(ins.to.tmp_id())) place_high_words(ins, work, size / word_bytes);
}

void InstructionSelector::place_word_stores(ssa::Ref value, u32 size, const ValueLocation &memory,
                                            ralloc::RegisterID work) {
  for (u32 word = 0; word < size / word_bytes; ++word)
    place_move(work, word_location(value, word), with_offset(memory, word_offset(size, word)), word_bytes);
}

void InstructionSelector::select_wide_copy(const ssa::Ins &ins, ssa::ProgramPoint point) {
  if (ins.args[0] == ins.to) return;
  // Only the result of a trunc to i16 can be in a register.
  else if (const ralloc::RegisterID reg = _registers[ins.to.tmp_id().value])
    return place_word(LDW, reg, ins.args[0], 0);

  const ScratchRegister work = scavenge_register(point);
  for (u32 word = 0; word < ssa::size_of(ins.cls) / word_bytes; ++word)
    place_move(work.reg, word_location(ins.args[0], word), word_location(ins.to, word), word_bytes);
  if (work.pushed) pop(work.reg);
}

void InstructionSelector::select_wide_shift(const ssa::Ins &ins, ssa::ProgramPoint point, u32 count) {
  const ssa::Ref operand = ins.args[0];
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  const u32 word_shift = count / word_bits, bit_shift = count % word_bits;
  // Result words that receive no operand bits are 0 or copies of the sign.
  const u32 source_words = words - word_shift;
  const bool is_left = ins.op.op == ssa::Op::Shl;
  const bool needs_pair = bit_shift != 0 && source_words > 1;

  ScratchRegister work{register_a};
  bool a_pushed = false, x_pushed = false;
  if (needs_pair) {
    a_pushed = is_register_used(register_a, point);
    x_pushed = is_register_used(register_x, point);
    if (a_pushed) push(register_a);
    if (x_pushed) push(register_x);
  } else work = scavenge_register(point);

  // The result may share the operand's slot, so store from the high word down for shl and from the low word up for shr
  // and sar.
  const auto result_word = [&](u32 i) { return is_left ? words - 1 - i : i; };
  for (u32 i = 0; i < source_words; ++i) {
    const u32 word = result_word(i), source = is_left ? word - word_shift : word + word_shift;
    if (needs_pair && i + 1 < source_words)
      work.reg = place_pair_shift(ins.op.op, operand, is_left ? source - 1 : source, bit_shift);
    else if (needs_pair && !reverses_pair_shift(bit_shift)) {
      // The previous iteration already computed this word in the other register.
      work.reg = work.reg == register_a ? register_x : register_a;
      if (ins.op.op == ssa::Op::Shr) {
        const u64 kept = bits::mask(word_bytes) >> bit_shift;
        place(AND, work.reg, pep::AddrMode::I, word_immediate(kept, Radix::Hexadecimal));
      }
    } else place_shifted_word(ins.op.op, word_location(operand, source), work.reg, bit_shift);
    place_word(STW, work.reg, ins.to, word);
  }

  // The remaining words of a sar are copies of the last word's sign, and the register still holds that word.
  if (word_shift != 0) {
    if (ins.op.op != ssa::Op::Sar) place(LDW, work.reg, pep::AddrMode::I, word_immediate(0));
    // After a shift by 15, every bit of the word is already a copy of the sign.
    else if (bit_shift != word_bits - 1) place_sign_copies(work.reg);
    for (u32 i = source_words; i < words; ++i) place_word(STW, work.reg, ins.to, result_word(i));
  }

  if (x_pushed) restore(register_x, point);
  if (a_pushed) restore(register_a, point);
  if (work.pushed) pop(work.reg);
}

ralloc::RegisterID InstructionSelector::place_pair_shift(ssa::Op op, ssa::Ref value, u32 low_word, u32 count) {
  const bool is_reversed = reverses_pair_shift(count);
  const bool goes_left = (op == ssa::Op::Shl) != is_reversed;
  place_word(LDW, register_a, value, low_word + 1);
  place_word(LDW, register_x, value, low_word);
  const ralloc::RegisterID result = goes_left ? register_a : register_x, other = goes_left ? register_x : register_a;
  for (u32 step = 0; step < (is_reversed ? word_bits - count : count); ++step) {
    place(goes_left ? ASL : ASR, other);
    place(goes_left ? ROL : ROR, result);
  }
  return result;
}

void InstructionSelector::place_high_words(const ssa::Ins &ins, ralloc::RegisterID work, u32 first_word) {
  const u32 words = ssa::size_of(ins.cls) / word_bytes;
  if (first_word >= words) return;
  else if (ins.op.type().encoding == ssa::Encoding::Signed) place_sign_copies(work);
  else place(LDW, work, pep::AddrMode::I, word_immediate(0));

  for (u32 word = first_word; word < words; ++word) place_word(STW, work, ins.to, word);
}

} // namespace pepp::tc::backend::pep10
