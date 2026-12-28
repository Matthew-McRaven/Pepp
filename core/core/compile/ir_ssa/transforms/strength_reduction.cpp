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
#include <algorithm>
#include <bit>
#include <optional>
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/arithmetic.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {
// Returns the base-2 logarithm of a constant truncated to the class's width. Returns nullopt for any other value.
std::optional<i64> power_of_two(const Function &fn, Ref ref, ValueClass cls) {
  const auto value = integer_constant(fn, ref);
  if (!value) return std::nullopt;
  // Mask first, since -32768 in i16 is also 32768.
  const u64 masked = static_cast<u64>(*value) & mask_of(cls);
  if (!std::has_single_bit(masked)) return std::nullopt;
  return std::countr_zero(masked);
}

i64 low_mask(i64 exponent) { return static_cast<i64>(bits::mask_bits(static_cast<u8>(exponent))); }

// Replaces the instruction's operation and operands, and returns true.
bool rewrite(Ins &ins, Opcode opcode, Ref lhs, Ref rhs = {}) {
  ins.op = Operation{opcode};
  ins.args = {lhs, rhs};
  return true;
}

// Returns false unless it rewrites a udiv or urem by a power of two. Callers must pass an integer instruction.
bool strength_reduce_unsigned(Function &fn, Ins &ins) {
  const auto con = [&](i64 value) { return fn.get_con(Con{value}); };
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  if (!exponent) return false;
  if (ins.op.opcode == Opcode::Udiv) return rewrite(ins, Opcode::Shr, ins.args[0], con(*exponent));
  else if (ins.op.opcode == Opcode::Urem) return rewrite(ins, Opcode::And, ins.args[0], con(low_mask(*exponent)));
  return false;
}

// Returns false unless it rewrites a div or rem by a positive power of two. Callers must pass an integer instruction
// and place it after this call, which places its new operands.
bool strength_reduce_signed(Builder &builder, Function &fn, Ins &ins) {
  if (ins.op.opcode != Opcode::Div && ins.op.opcode != Opcode::Rem) return false;
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  const i64 sign_bit_index = width_of(ins.cls) - 1;
  // The sign bit alone is the class's minimum, a negative divisor.
  if (!exponent || *exponent == sign_bit_index) return false;

  const bool is_division = ins.op.opcode == Opcode::Div;
  const Ref dividend = ins.args[0];
  const auto con = [&](i64 value) { return fn.get_con(Con{value}); };
  if (*exponent == 0) return rewrite(ins, Opcode::Copy, is_division ? dividend : con(0));

  // C division truncates toward zero (C23 6.5.5p7) and sar rounds down, so bias a negative dividend.
  const auto place = [&](Opcode opcode, Ref lhs, Ref rhs) {
    return builder.place(Operation{opcode}, ins.cls, {lhs, rhs});
  };
  const i64 mask = low_mask(*exponent);
  Ref bias;
  if (*exponent == 1) bias = place(Opcode::Shr, dividend, con(sign_bit_index));
  else {
    const Ref sign = place(Opcode::Sar, dividend, con(sign_bit_index));
    bias = place(Opcode::And, sign, con(mask));
  }
  const Ref sum = place(Opcode::Add, dividend, bias);
  if (is_division) return rewrite(ins, Opcode::Sar, sum, con(*exponent));
  return rewrite(ins, Opcode::Sub, dividend, place(Opcode::And, sum, con(~mask)));
}

// The nonzero digits of a number written with the digits 1, 0 and -1, each held as the bit at its index.
struct SignedDigits {
  u64 positive, negative;
};

// Returns the most add and sub instructions worth placing instead of a mul of the value class.
int max_mul_adds(Architecture arch, ValueClass cls) {
  switch (arch) {
  case Architecture::PEP8: [[fallthrough]];
  case Architecture::PEP9: [[fallthrough]];
  case Architecture::PEP10: return cls == ValueClass::I16 ? 3 : cls == ValueClass::I32 ? 1 : 0;
  default: return 0;
  }
}

// Returns the non-adjacent form of a constant truncated to the class's width, but with a leading 1 0 -1 as the shorter
// 1 1. Returns nullopt for any other value, if the highest digit is not 1, or if the adds and subs exceed the limit.
std::optional<SignedDigits> multiplier_digits(const Function &fn, Ref ref, ValueClass cls, int max_adds) {
  const auto value = integer_constant(fn, ref);
  if (!value) return std::nullopt;
  const u64 multiplier = static_cast<u64>(*value) & mask_of(cls), half = multiplier >> 1, sum = multiplier + half;
  // Mask off a digit carried past the width.
  const u64 nonzero = (half ^ sum) & mask_of(cls);
  u64 positive = sum & nonzero, negative = half & nonzero;
  // The masks share no bit, so the larger one holds the highest digit.
  if (positive <= negative || std::popcount(nonzero) - 1 > max_adds) return std::nullopt;
  const u64 top = std::bit_floor(positive);
  if (negative & (top >> 2)) {
    positive ^= top | (top >> 1) | (top >> 2);
    negative ^= top >> 2;
  }
  return SignedDigits{positive, negative};
}

// Places the shifts, adds and subs computing the product, rewrites the mul as the last one, and returns true.
bool rewrite_as_shifts(Builder &builder, Function &fn, Ins &ins, Ref x, SignedDigits digits) {
  u64 rest = digits.positive | digits.negative;
  // The index of the last digit applied to the product.
  i64 index = std::bit_width(rest) - 1;
  Ref product = x;
  for (rest ^= u64{1} << index; rest != 0; rest ^= u64{1} << index) {
    const i64 next = std::bit_width(rest) - 1;
    const Ref shifted = builder.place(Operation{Opcode::Shl}, ins.cls, {product, fn.get_con(Con{index - next})});
    index = next;
    const Opcode opcode = (digits.negative >> index) & 1 ? Opcode::Sub : Opcode::Add;
    // No shift follows the digit at index 0.
    if (index == 0) return rewrite(ins, opcode, shifted, x);
    product = builder.place(Operation{opcode}, ins.cls, {shifted, x});
  }
  return rewrite(ins, Opcode::Shl, product, fn.get_con(Con{index}));
}

// Returns false unless it rewrites a mul by a constant as shifts, adds and subs. Callers must pass an integer
// instruction and place it after this call, which places its new operands.
bool strength_reduce_mul(Builder &builder, Function &fn, Ins &ins, Architecture arch) {
  if (ins.op.opcode != Opcode::Mul) return false;
  for (std::size_t i = 0; i < 2; ++i)
    if (const auto digits = multiplier_digits(fn, ins.args[i], ins.cls, max_mul_adds(arch, ins.cls)))
      return rewrite_as_shifts(builder, fn, ins, ins.args[1 - i], *digits);
  return false;
}

// Returns false unless it rewrites a rem or urem to reuse an earlier quotient. Callers must place it after this call.
bool decompose_remainder(Builder &builder, Function &fn, Ins &ins, Architecture arch) {
  if (ins.op.opcode != Opcode::Rem && ins.op.opcode != Opcode::Urem) return false;
  const auto digits = multiplier_digits(fn, ins.args[1], ins.cls, max_mul_adds(arch, ins.cls));
  // Skip an undef dividend, since two reads of it may differ.
  if (!digits || ins.args[0] == undef) return false;
  const Opcode division_opcode = ins.op.opcode == Opcode::Rem ? Opcode::Div : Opcode::Udiv;
  const auto &placed = builder.current()->ins;
  const auto division = std::ranges::find_if(placed, [&](const Ins &earlier) {
    return earlier.op.opcode == division_opcode && earlier.cls == ins.cls && earlier.args == ins.args;
  });
  if (division == placed.end()) return false;
  Ins product{Operation{Opcode::Mul}, ins.cls, fn.new_tmp(ins.cls)};
  rewrite_as_shifts(builder, fn, product, division->to, *digits);
  builder.place(product);
  return rewrite(ins, Opcode::Sub, ins.args[0], product.to);
}

// Returns the index of the cmp's operand which is not the value.
std::size_t other_operand(const Ins &cmp, Ref value) { return cmp.args[0] == value ? 1 : 0; }

// Returns true if the value is used, and only by brif or an eq or ne cmp with a constant in the type's range.
bool is_only_used_in_equality_comparison(const Function &fn, const UseDefLists &lists, Ref value, DataType type) {
  const auto uses = lists.uses(value.tmp_id());
  return !uses.empty() && std::ranges::all_of(uses, [&](const Use &use) {
    if (use.kind != UseKind::Ins)
      return use.kind == UseKind::Terminator && use.point.block->terminator.op == TerminatorOp::Brif;
    const Ins &cmp = *use.point.ins();
    if (cmp.op.opcode != Opcode::Cmp || !is_equality(cmp.op.predicate())) return false;
    const auto constant = integer_constant(fn, cmp.args[other_operand(cmp, value)]);
    if (!constant) return false;
    // Sign-extend from the class's width first, since 65535 in i16 is also -1.
    const u64 raw = static_cast<u64>(*constant);
    return extended_value(type, raw) == static_cast<u64>(sign_extend(raw, class_of(fn, value)));
  });
}

// Returns true if the value is used, and only as the data of integer exts and stores no wider than the given width.
bool has_all_n_bit_users(const UseDefLists &lists, Ref value, u8 width) {
  const auto uses = lists.uses(value.tmp_id());
  return !uses.empty() && std::ranges::all_of(uses, [&](const Use &use) {
    if (use.kind != UseKind::Ins) return false;
    const Ins &user = *use.point.ins();
    if (user.op.opcode == Opcode::Store)
      return user.args[1] != value && user.op.type().encoding == Encoding::Bits && user.op.type().bits <= width;
    return user.op.opcode == Opcode::Ext && user.op.type().encoding != Encoding::Float && user.op.type().bits <= width;
  });
}

// Callers must pass a load or ext.
void rewrite_as_unsigned(Ins &ins) {
  const DataType type{Encoding::Unsigned, ins.op.type().bits};
  ins.op = ins.op.opcode == Opcode::Load ? Operation::memory(Opcode::Load, type, ins.op.flags())
                                         : Operation{Opcode::Ext, type};
}

// Zero-extends the constants compared with the result of the load or ext.
void zero_extend_constants(Function &fn, const UseDefLists &lists, const Ins &ins) {
  for (const Use &use : lists.uses(ins.to.tmp_id())) {
    if (use.kind != UseKind::Ins) continue;
    Ins &cmp = ins_at(fn, use.point);
    Ref &constant = cmp.args[other_operand(cmp, ins.to)];
    const u64 extended = *extended_value(ins.op.type(), static_cast<u64>(*integer_constant(fn, constant)));
    constant = fn.get_con(Con{static_cast<i64>(extended)});
  }
}

// Rewrites a load or ext if no user needs its upper bits, and returns the number of instructions changed.
u64 rewrite_extension(Function &fn, const UseDefLists &lists, Ins &ins) {
  const bool is_signed = ins.op.type().encoding == Encoding::Signed;
  if (is_signed && is_only_used_in_equality_comparison(fn, lists, ins.to, ins.op.type())) {
    rewrite_as_unsigned(ins);
    zero_extend_constants(fn, lists, ins);
    return 1;
  } else if (!has_all_n_bit_users(lists, ins.to, ins.op.type().bits)) return 0;
  else if (ins.op.opcode == Opcode::Load && is_signed) {
    rewrite_as_unsigned(ins);
    u64 ret = 1;
    for (const Use &use : lists.uses(ins.to.tmp_id())) {
      Ins &user = ins_at(fn, use.point);
      if (user.op != Operation{Opcode::Ext, ins.op.type()} || user.cls != ins.cls) continue;
      rewrite(user, Opcode::Copy, ins.to);
      ++ret;
    }
    return ret;
  } else if (ins.op.opcode == Opcode::Ext && class_of(fn, ins.args[0]) == ins.cls) {
    rewrite(ins, Opcode::Copy, ins.args[0]);
    return 1;
  }
  return 0;
}

// Rewrites loads and exts whose upper bits no user needs, and returns the rewrite count.
u64 rewrite_extensions(Function &fn) {
  const UseDefLists lists(fn);
  u64 ret = 0;
  for (Block *block : fn.blocks)
    for (Ins &ins : block->ins) {
      if (ins.op.opcode != Opcode::Load && ins.op.opcode != Opcode::Ext) continue;
      const Encoding encoding = ins.op.type().encoding;
      if (encoding == Encoding::Signed || encoding == Encoding::Unsigned) ret += rewrite_extension(fn, lists, ins);
    }
  return ret;
}

} // namespace

void strength_reduction(Function &fn, const Module &module, PassContext &context) {
  Builder builder(fn);
  // The walk below empties the blocks, so rewrite the extensions first.
  u64 strength_reductions = rewrite_extensions(fn);
  rewrite_instructions(fn, builder, [&](Ins &ins) {
    if (is_integer(ins.cls) && (strength_reduce_unsigned(fn, ins) || strength_reduce_signed(builder, fn, ins) ||
                                strength_reduce_mul(builder, fn, ins, module.layout.arch) ||
                                decompose_remainder(builder, fn, ins, module.layout.arch)))
      ++strength_reductions;
    builder.place(ins);
  });
  context.count(fn, StrengthReductionCounter::StrengthReductions, strength_reductions);
}

} // namespace pepp::tc::ssa
