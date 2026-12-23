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

#include "core/compile/ir_ssa/analysis/known_widths.hpp"
#include <algorithm>
#include "core/compile/ir_ssa/op.hpp"
#include "core/compile/ir_ssa/value_class.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::ssa {

namespace {

// Returns the widths clamped to the class. significant_bits is also at most one above active_bits, since one zero above
// the active bits serves as the sign.
Widths clamp_widths(int active, int significant, ValueClass cls) {
  const int width = width_of(cls);
  active = std::clamp(active, 0, width);
  significant = std::clamp(significant, 1, std::min(active + 1, width));
  return {static_cast<u8>(active), static_cast<u8>(significant)};
}

// Returns the widths of an unknown value.
Widths class_widths(ValueClass cls) { return clamp_widths(width_of(cls), width_of(cls), cls); }

// Returns the widths of an integer constant read at the class.
Widths constant_widths(i64 value, ValueClass cls) {
  return clamp_widths(bits::unsigned_bitcount(static_cast<u64>(value) & mask_of(cls)),
                      bits::signed_bitcount(sign_extend(value, cls)), cls);
}

// Returns the widths of a value extended from a data type, given the widths of the source bits.
Widths extended_widths(DataType type, Widths source, ValueClass cls) {
  const int type_bits = type.bits;
  if (type.encoding == Encoding::Unsigned)
    return clamp_widths(std::min<int>(type_bits, source.active_bits), type_bits + 1, cls);
  else if (type.encoding != Encoding::Signed) return class_widths(cls);
  // A source with fewer active bits than the type has a clear sign bit, so extending it keeps its value.
  const int active = source.active_bits < type_bits ? source.active_bits : width_of(cls);
  return clamp_widths(active, std::min<int>(type_bits, source.significant_bits), cls);
}

// Returns the widths of a load, parameter or call result from the data type alone.
Widths extended_widths(DataType type, ValueClass cls) { return extended_widths(type, class_widths(cls), cls); }

// Returns the widths of `and`, `or` or `xor`.
Widths bitwise_widths(Op op, Widths lhs, Widths rhs, ValueClass cls) {
  const u8 active =
      op == Op::And ? std::min(lhs.active_bits, rhs.active_bits) : std::max(lhs.active_bits, rhs.active_bits);
  return clamp_widths(active, std::max(lhs.significant_bits, rhs.significant_bits), cls);
}

// Returns the widths of an add, sub or mul.
Widths arithmetic_widths(Op op, Widths lhs, Widths rhs, ValueClass cls) {
  const int active = std::max(lhs.active_bits, rhs.active_bits);
  const int significant = std::max(lhs.significant_bits, rhs.significant_bits);
  if (op == Op::Add) return clamp_widths(active + 1, significant + 1, cls);
  // A difference may be negative and so have its top bit set.
  else if (op == Op::Sub) return clamp_widths(width_of(cls), significant + 1, cls);
  return clamp_widths(lhs.active_bits + rhs.active_bits, lhs.significant_bits + rhs.significant_bits, cls);
}

// Returns the widths of a shl, shr or sar. Callers must pass a count below the width of the class.
Widths shifted_widths(Op op, Widths lhs, int count, ValueClass cls) {
  const int width = width_of(cls);
  if (op == Op::Shl) return clamp_widths(lhs.active_bits + count, lhs.significant_bits + count, cls);
  else if (op == Op::Shr) return clamp_widths(lhs.active_bits - count, width, cls);
  const bool may_be_negative = lhs.active_bits == width;
  return clamp_widths(may_be_negative ? width : lhs.active_bits - count, lhs.significant_bits - count, cls);
}

// Returns the widths of a udiv, div, urem or rem by a constant. A zero divisor, or a negative one in a div or rem,
// gives class widths.
Widths divided_widths(Op op, Widths lhs, i64 divisor, ValueClass cls) {
  const bool is_signed = op == Op::Div || op == Op::Rem;
  const u64 unsigned_divisor = static_cast<u64>(divisor) & mask_of(cls);
  if (unsigned_divisor == 0 || (is_signed && sign_extend(unsigned_divisor, cls) < 0)) return class_widths(cls);
  const int width = width_of(cls);
  const bool may_be_negative = is_signed && lhs.active_bits == width;
  if (op == Op::Urem || op == Op::Rem) {
    // The magnitude of a remainder is at most divisor - 1.
    const int limit = bits::unsigned_bitcount(unsigned_divisor - 1);
    return clamp_widths(may_be_negative ? width : limit, limit + 1, cls);
  }
  const int log2_divisor = bits::unsigned_bitcount(unsigned_divisor) - 1;
  return clamp_widths(may_be_negative ? width : lhs.active_bits - log2_divisor,
                      is_signed ? lhs.significant_bits - log2_divisor : width, cls);
}

// Returns the widths of an integer instruction's result, computed from those of its operands.
Widths result_widths(const Function &fn, const KnownWidths &known, const Ins &ins) {
  const ValueClass cls = ins.cls;
  const Op op = ins.op.op;
  const auto operand = [&](u32 index) { return known.resolve(ins.args[index], cls); };
  switch (op) {
  case Op::Copy: [[fallthrough]];
  case Op::Trunc: return clamp_widths(operand(0).active_bits, operand(0).significant_bits, cls);
  case Op::Load: return extended_widths(ins.op.type(), cls);
  case Op::Call: return extended_widths(fn.calls[ins.args[1].index].signature.result.type, cls);
  case Op::Ext: return extended_widths(ins.op.type(), operand(0), cls);
  case Op::Cmp: return constant_widths(1, cls);
  case Op::And: [[fallthrough]];
  case Op::Or: [[fallthrough]];
  case Op::Xor: return bitwise_widths(op, operand(0), operand(1), cls);
  case Op::Add: [[fallthrough]];
  case Op::Sub: [[fallthrough]];
  case Op::Mul: return arithmetic_widths(op, operand(0), operand(1), cls);
  case Op::Shl: [[fallthrough]];
  case Op::Shr: [[fallthrough]];
  case Op::Sar: {
    const auto count = integer_constant(fn, ins.args[1]);
    if (count && static_cast<u64>(*count) < width_of(cls))
      return shifted_widths(op, operand(0), static_cast<int>(*count), cls);
    return class_widths(cls);
  }
  case Op::Udiv: [[fallthrough]];
  case Op::Div: [[fallthrough]];
  case Op::Urem: [[fallthrough]];
  case Op::Rem: {
    const auto divisor = integer_constant(fn, ins.args[1]);
    return divisor ? divided_widths(op, operand(0), *divisor, cls) : class_widths(cls);
  }
  default: return class_widths(cls);
  }
}

} // namespace

KnownWidths::KnownWidths(const Function &fn, const ControlFlowGraph &cfg) : _fn(fn), _widths(fn.tmps.size()) {
  if (const Block *start = fn.start())
    for (std::size_t i = 0; i < start->params.size(); ++i) {
      const TmpID param = start->params[i];
      _widths[param.value] = extended_widths(fn.signature.params[i].type, fn.tmps[param.value].cls);
    }
  bool changed = false;
  const auto join = [&](TmpID id, Widths widths) {
    Widths &current = _widths[id.value];
    const Widths joined{std::max(current.active_bits, widths.active_bits),
                        std::max(current.significant_bits, widths.significant_bits)};
    changed |= joined != current;
    current = joined;
  };
  // The loop terminates, since widths only grow and never exceed their class.
  do {
    changed = false;
    for (const Block *block : cfg.rpo) {
      for (const Ins &ins : block->ins)
        if (ins.to && is_integer(ins.cls)) join(TmpID{ins.to.index}, result_widths(fn, *this, ins));
      for (const BlockCall &target : block->jump.successors())
        for (std::size_t i = 0; i < target.args.size(); ++i) {
          const TmpID param = target.block->params[i];
          join(param, resolve(target.args[i], fn.tmps[param.value].cls));
        }
    }
  } while (changed);
}

Widths KnownWidths::resolve(Ref ref, ValueClass cls) const {
  if (ref.is_tmp()) return _widths[ref.index];
  else if (const auto value = integer_constant(_fn, ref)) return constant_widths(*value, cls);
  return class_widths(cls);
}

} // namespace pepp::tc::ssa
