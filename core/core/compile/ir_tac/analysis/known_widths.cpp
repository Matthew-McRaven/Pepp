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

#include "core/compile/ir_tac/analysis/known_widths.hpp"
#include <algorithm>
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::tac {

namespace {

// Clamps the widths to the class. significant_bits is at most active_bits + 1, since a zero above the active bits
// serves as the sign.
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
Widths bitwise_widths(Opcode opcode, Widths lhs, Widths rhs, ValueClass cls) {
  const u8 active =
      opcode == Opcode::And ? std::min(lhs.active_bits, rhs.active_bits) : std::max(lhs.active_bits, rhs.active_bits);
  return clamp_widths(active, std::max(lhs.significant_bits, rhs.significant_bits), cls);
}

// Returns the widths of an add, sub or mul.
Widths arithmetic_widths(Opcode opcode, Widths lhs, Widths rhs, ValueClass cls) {
  const int active = std::max(lhs.active_bits, rhs.active_bits);
  const int significant = std::max(lhs.significant_bits, rhs.significant_bits);
  if (opcode == Opcode::Add) return clamp_widths(active + 1, significant + 1, cls);
  // A difference may be negative and so have its top bit set.
  else if (opcode == Opcode::Sub) return clamp_widths(width_of(cls), significant + 1, cls);
  return clamp_widths(lhs.active_bits + rhs.active_bits, lhs.significant_bits + rhs.significant_bits, cls);
}

// Returns the widths of a shl, shr or sar. Callers must pass a count below the width of the class.
Widths shifted_widths(Opcode opcode, Widths lhs, int count, ValueClass cls) {
  const int width = width_of(cls);
  if (opcode == Opcode::Shl) return clamp_widths(lhs.active_bits + count, lhs.significant_bits + count, cls);
  else if (opcode == Opcode::Shr) return clamp_widths(lhs.active_bits - count, width, cls);
  const bool may_be_negative = lhs.active_bits == width;
  return clamp_widths(may_be_negative ? width : lhs.active_bits - count, lhs.significant_bits - count, cls);
}

// Returns class widths for a zero divisor, or a negative one in a div or rem.
Widths divided_widths(Opcode opcode, Widths lhs, i64 divisor, ValueClass cls) {
  const bool is_signed = opcode == Opcode::Div || opcode == Opcode::Rem;
  const u64 unsigned_divisor = static_cast<u64>(divisor) & mask_of(cls);
  if (unsigned_divisor == 0 || (is_signed && sign_extend(unsigned_divisor, cls) < 0)) return class_widths(cls);
  const int width = width_of(cls);
  const bool may_be_negative = is_signed && lhs.active_bits == width;
  if (opcode == Opcode::Urem || opcode == Opcode::Rem) {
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
  const Opcode opcode = ins.op.opcode;
  const auto operand = [&](u32 index) { return known.resolve(ins.args[index], cls); };
  switch (opcode) {
  case Opcode::Copy: [[fallthrough]];
  case Opcode::Trunc: return clamp_widths(operand(0).active_bits, operand(0).significant_bits, cls);
  case Opcode::Load: return extended_widths(ins.op.type(), cls);
  case Opcode::Call: return extended_widths(call_site(fn, ins).signature.result.type, cls);
  case Opcode::Ext: return extended_widths(ins.op.type(), operand(0), cls);
  case Opcode::Cmp: return constant_widths(1, cls);
  case Opcode::And: [[fallthrough]];
  case Opcode::Or: [[fallthrough]];
  case Opcode::Xor: return bitwise_widths(opcode, operand(0), operand(1), cls);
  case Opcode::Add: [[fallthrough]];
  case Opcode::Sub: [[fallthrough]];
  case Opcode::Mul: return arithmetic_widths(opcode, operand(0), operand(1), cls);
  case Opcode::Shl: [[fallthrough]];
  case Opcode::Shr: [[fallthrough]];
  case Opcode::Sar: {
    const auto count = integer_constant(fn, ins.args[1]);
    if (count && static_cast<u64>(*count) < width_of(cls))
      return shifted_widths(opcode, operand(0), static_cast<int>(*count), cls);
    return class_widths(cls);
  }
  case Opcode::Udiv: [[fallthrough]];
  case Opcode::Div: [[fallthrough]];
  case Opcode::Urem: [[fallthrough]];
  case Opcode::Rem: {
    const auto divisor = integer_constant(fn, ins.args[1]);
    return divisor ? divided_widths(opcode, operand(0), *divisor, cls) : class_widths(cls);
  }
  default: return class_widths(cls);
  }
}

} // namespace

KnownWidths::KnownWidths(const Function &fn, const ControlFlowGraph &cfg) : _fn(fn), _widths(fn.tmps.size()) {
  if (const Block *entry = fn.entry())
    for (std::size_t i = 0; i < entry->params.size(); ++i) {
      const TmpID param = entry->params[i];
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
      for (const BlockCall &successor : block->terminator.successors)
        for (std::size_t i = 0; i < successor.args.size(); ++i) {
          const TmpID param = successor.block->params[i];
          join(param, resolve(successor.args[i], fn.tmps[param.value].cls));
        }
    }
  } while (changed);
}

Widths KnownWidths::resolve(Ref ref, ValueClass cls) const {
  if (ref.is_tmp()) return _widths[ref.index];
  else if (const auto value = integer_constant(_fn, ref)) return constant_widths(*value, cls);
  return class_widths(cls);
}

} // namespace pepp::tc::tac
