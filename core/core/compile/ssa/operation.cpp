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

#include "core/compile/ssa/operation.hpp"

namespace pepp::tc::ssa {

OpFlags flags(const Operation &operation) noexcept {
  if (operation.op == Op::Cmp) return compare_flags(operation.predicate, operation.type).value_or(OpFlags{});
  return op_info(operation.op).flags;
}

bool accepts_class(const Operation &operation, ValueClass cls, const c::DataLayout &layout) noexcept {
  const auto &info = op_info(operation.op);
  const auto &type = operation.type;
  const auto class_bits = 8 * size_of(cls);
  if (info.first_operand[cls] == OperandKind::Invalid) return false;
  else if (info.result_constraint == ResultConstraint::Pointer) return cls == pointer_class(layout);
  else if (info.result_constraint == ResultConstraint::Any || type.bits == 0) return true;
  else if (is_integer(cls) != (type.encoding != Encoding::Float)) return false;
  switch (info.result_constraint) {
  case ResultConstraint::WiderOrEqual: return type.bits <= class_bits;
  case ResultConstraint::Wider: return type.bits < class_bits;
  case ResultConstraint::Narrower: return type.bits > class_bits;
  case ResultConstraint::Any:
  case ResultConstraint::Pointer: break;
  }
  return true;
}

bool accepts_type(const Operation &operation) noexcept {
  using namespace bits;
  const auto &info = op_info(operation.op);
  if (operation.type.bits == 0) return none(info.encodings) || info.type_optional;
  return any(info.encodings & operation.type.encoding);
}

} // namespace pepp::tc::ssa
