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

#include "core/compile/ir_ssa/interpret/arithmetic.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {

u8 width_of(ValueClass cls) noexcept { return size_of(cls) * 8; }
i64 as_signed(u64 value, u8 width) noexcept { return static_cast<i64>(bits::sign_extend_bits(value, width)); }
u64 zero_extend(u64 value, u8 width) noexcept { return value & bits::mask_bits(width); }

// Returns the quotient or remainder, failing for a zero divisor. The most negative value divided by -1 wraps.
std::expected<u64, RunErrorCode> divide(Op op, u64 lhs, u64 rhs, u8 width) {
  if (zero_extend(rhs, width) == 0) return std::unexpected(RunErrorCode::DivisionByZero);
  else if (op == Op::Udiv) return zero_extend(lhs, width) / zero_extend(rhs, width);
  else if (op == Op::Urem) return zero_extend(lhs, width) % zero_extend(rhs, width);
  const i64 dividend = as_signed(lhs, width), divisor = as_signed(rhs, width);
  // C++ leaves INT64_MIN / -1 undefined, so negate in unsigned arithmetic.
  if (divisor == -1) return op == Op::Div ? 0 - static_cast<u64>(dividend) : 0;
  return static_cast<u64>(op == Op::Div ? dividend / divisor : dividend % divisor);
}

// Returns the shifted value. Fails for a count of at least the width, which the IL leaves undefined.
std::expected<u64, RunErrorCode> shift(Op op, u64 lhs, u64 rhs, u8 width) {
  if (rhs >= width) return std::unexpected(RunErrorCode::ShiftOutOfRange);
  else if (op == Op::Shl) return lhs << rhs;
  else if (op == Op::Shr) return zero_extend(lhs, width) >> rhs;
  return static_cast<u64>(as_signed(lhs, width) >> rhs);
}

// Returns 1 if the integer operands, read at the width of the data type, satisfy the predicate, otherwise 0.
std::expected<u64, RunErrorCode> compare(const Operation &operation, u64 lhs, u64 rhs) {
  const DataType type = operation.type();
  if (type.encoding == Encoding::Float) return std::unexpected(RunErrorCode::Unsupported);
  const u64 left = zero_extend(lhs, type.bits), right = zero_extend(rhs, type.bits);
  const i64 signed_left = as_signed(lhs, type.bits), signed_right = as_signed(rhs, type.bits);
  switch (operation.predicate()) {
  case Predicate::Eq: return left == right;
  case Predicate::Ne: return left != right;
  case Predicate::Sge: return signed_left >= signed_right;
  case Predicate::Sgt: return signed_left > signed_right;
  case Predicate::Sle: return signed_left <= signed_right;
  case Predicate::Slt: return signed_left < signed_right;
  case Predicate::Uge: return left >= right;
  case Predicate::Ugt: return left > right;
  case Predicate::Ule: return left <= right;
  case Predicate::Ult: return left < right;
  default: return std::unexpected(RunErrorCode::Unsupported);
  }
}

// Returns the operand sign- or zero-extended from the width of the data type, as the type's encoding says.
std::expected<u64, RunErrorCode> extend(const Operation &operation, u64 lhs) {
  const DataType type = operation.type();
  if (type.encoding == Encoding::Signed) return bits::sign_extend_bits(lhs, type.bits);
  else if (type.encoding == Encoding::Unsigned) return zero_extend(lhs, type.bits);
  return std::unexpected(RunErrorCode::Unsupported);
}

// Returns the unmasked result of the operation.
std::expected<u64, RunErrorCode> unmasked_result(const Operation &operation, ValueClass cls, u64 lhs, u64 rhs) {
  const u8 width = width_of(cls);
  // Copy and bitcast only move bits, so they work on floating-point classes.
  if (operation.op == Op::Copy || operation.op == Op::Bitcast) return lhs;
  else if (is_floating(cls)) return std::unexpected(RunErrorCode::Unsupported);
  switch (operation.op) {
  case Op::Add: return lhs + rhs;
  case Op::Sub: return lhs - rhs;
  case Op::Neg: return 0 - lhs;
  case Op::Mul: return lhs * rhs;
  case Op::And: return lhs & rhs;
  case Op::Or: return lhs | rhs;
  case Op::Xor: return lhs ^ rhs;
  case Op::Div: [[fallthrough]];
  case Op::Rem: [[fallthrough]];
  case Op::Udiv: [[fallthrough]];
  case Op::Urem: return divide(operation.op, lhs, rhs, width);
  case Op::Sar: [[fallthrough]];
  case Op::Shr: [[fallthrough]];
  case Op::Shl: return shift(operation.op, lhs, rhs, width);
  case Op::Cmp: return compare(operation, lhs, rhs);
  case Op::Ext: return extend(operation, lhs);
  case Op::Trunc: return lhs;
  default: return std::unexpected(RunErrorCode::Unsupported);
  }
}

} // namespace

std::expected<u64, RunErrorCode> evaluate(const Operation &operation, ValueClass cls, u64 lhs, u64 rhs) {
  return unmasked_result(operation, cls, lhs, rhs).transform([cls](u64 value) {
    return zero_extend(value, width_of(cls));
  });
}

} // namespace pepp::tc::ssa
