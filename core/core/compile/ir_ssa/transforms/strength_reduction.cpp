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
#include "core/compile/ir_ssa/transforms/strength_reduction.hpp"
#include <bit>
#include <optional>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {
// Returns the base-2 logarithm of a constant truncated to the class's width, or nullopt if the truncated value is no
// power of two.
std::optional<i64> power_of_two(const Function &fn, Ref ref, ValueClass cls) {
  const auto value = integer_constant(fn, ref);
  if (!value) return std::nullopt;
  // Mask first, since -32768 in i16 is also 32768.
  const u64 masked = static_cast<u64>(*value) & mask_of(cls);
  if (!std::has_single_bit(masked)) return std::nullopt;
  return std::countr_zero(masked);
}

// Returns a value with as many low bits set as the exponent.
i64 low_mask(i64 exponent) { return static_cast<i64>(bits::mask_bits(static_cast<u8>(exponent))); }

// Replaces the instruction's operation and operands, and returns true.
bool rewrite(Ins &ins, Op op, Ref lhs, Ref rhs = {}) {
  ins.op = Operation{op};
  ins.args = {lhs, rhs};
  return true;
}

// Rewrites a multiplication, unsigned division or unsigned remainder by a power of two as a left shift, right shift or
// mask. Returns false for any other instruction or operand. Callers must pass an integer instruction.
bool strength_reduce(Builder &builder, const Function &fn, Ins &ins) {
  const auto con = [&](i64 value) { return builder.get_con(Con{value}); };
  if (ins.op.op == Op::Mul) {
    for (std::size_t i = 0; i < 2; ++i)
      if (const auto exponent = power_of_two(fn, ins.args[i], ins.cls))
        return rewrite(ins, Op::Shl, ins.args[1 - i], con(*exponent));
    return false;
  }
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  if (!exponent) return false;
  if (ins.op.op == Op::Udiv) return rewrite(ins, Op::Shr, ins.args[0], con(*exponent));
  else if (ins.op.op == Op::Urem) return rewrite(ins, Op::And, ins.args[0], con(low_mask(*exponent)));
  return false;
}

// Rewrites a signed division or remainder by a positive power of two as a shift, subtraction or copy. Returns false
// for any other instruction or operand. Places the instructions computing the new operands, so callers must place the
// rewritten instruction after them. Callers must pass an integer instruction.
bool strength_reduce_signed(Builder &builder, const Function &fn, Ins &ins) {
  if (ins.op.op != Op::Div && ins.op.op != Op::Rem) return false;
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  const i64 sign_bit_index = width_of(ins.cls) - 1;
  // The sign bit alone is the class's minimum, a negative divisor.
  if (!exponent || *exponent == sign_bit_index) return false;

  const bool is_division = ins.op.op == Op::Div;
  const Ref dividend = ins.args[0];
  const auto con = [&](i64 value) { return builder.get_con(Con{value}); };
  if (*exponent == 0) return rewrite(ins, Op::Copy, is_division ? dividend : con(0));

  // C division truncates toward zero (C23 6.5.5p7), but sar rounds down, so add the divisor minus 1 to a negative
  // dividend.
  const auto place = [&](Op op, Ref lhs, Ref rhs) { return builder.place(Operation{op}, ins.cls, {lhs, rhs}); };
  const i64 mask = low_mask(*exponent);
  Ref bias;
  if (*exponent == 1) bias = place(Op::Shr, dividend, con(sign_bit_index));
  else {
    const Ref sign = place(Op::Sar, dividend, con(sign_bit_index));
    bias = place(Op::And, sign, con(mask));
  }
  const Ref sum = place(Op::Add, dividend, bias);
  if (is_division) return rewrite(ins, Op::Sar, sum, con(*exponent));
  return rewrite(ins, Op::Sub, dividend, place(Op::And, sum, con(~mask)));
}

} // namespace

void strength_reduction(Function &fn, const Module &, PassContext &context) {
  Builder builder(fn);
  u64 strength_reductions = 0;
  for (Block *block : fn.blocks) {
    const std::vector<Ins> old = std::move(block->ins);
    block->ins.clear();
    builder.switch_to_block(block);
    for (Ins ins : old) {
      // Give the location to any instruction placed before the original.
      builder.set_current_location(fn.locations[ins.location().value]);
      if (is_integer(ins.cls) && (strength_reduce(builder, fn, ins) || strength_reduce_signed(builder, fn, ins)))
        ++strength_reductions;
      builder.place(ins);
    }
  }
  context.count(fn, StrengthReductionCounter::StrengthReductions, strength_reductions);
}

} // namespace pepp::tc::ssa
