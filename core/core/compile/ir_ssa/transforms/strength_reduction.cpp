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

// Rewrites a multiplication, unsigned division or unsigned remainder by a power of two as a left shift, right shift or
// mask. Returns false for any other instruction or operand. Callers must pass an integer instruction.
bool strength_reduce(Builder &builder, const Function &fn, Ins &ins) {
  const auto rewrite = [&](Op op, Ref value, i64 operand) {
    ins.op = Operation{op};
    ins.args = {value, builder.get_con(Con{operand})};
    return true;
  };
  if (ins.op.op == Op::Mul) {
    for (std::size_t i = 0; i < 2; ++i)
      if (const auto exponent = power_of_two(fn, ins.args[i], ins.cls))
        return rewrite(Op::Shl, ins.args[1 - i], *exponent);
    return false;
  }
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  if (!exponent) return false;
  if (ins.op.op == Op::Udiv) return rewrite(Op::Shr, ins.args[0], *exponent);
  else if (ins.op.op == Op::Urem)
    return rewrite(Op::And, ins.args[0], static_cast<i64>(bits::mask_bits(static_cast<u8>(*exponent))));
  return false;
}

} // namespace

void strength_reduction(Function &fn, PassContext *context) {
  Builder builder(fn);
  u64 strength_reductions = 0;
  for (Block *block : fn.blocks)
    for (Ins &ins : block->ins)
      if (is_integer(ins.cls) && strength_reduce(builder, fn, ins)) ++strength_reductions;
  if (context) context->count(fn, StrengthReductionCounter::StrengthReductions, strength_reductions);
}

} // namespace pepp::tc::ssa
