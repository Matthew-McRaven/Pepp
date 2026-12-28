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

#include "core/compile/ir_tac/operation.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {

bool is_volatile(const Operation &operation) noexcept {
  using namespace bits;
  return opcode_info(operation.opcode).format == OperationFormat::Memory && any(operation.flags() & MemFlags::Volatile);
}

bool is_commutative(const Operation &operation) noexcept {
  if (operation.opcode != Opcode::Cmp) return opcode_info(operation.opcode).commutative;
  const Predicate predicate = operation.predicate();
  return predicate == Predicate::Eq || predicate == Predicate::Ne || predicate == Predicate::O ||
         predicate == Predicate::Uo;
}

DataType unsuffixed_type(Opcode opcode, ValueClass first_operand_class) noexcept {
  using namespace bits;
  if (none(opcode_info(opcode).encodings & (Encoding::Bits | Encoding::Float))) return {};
  return data_type_of(first_operand_class);
}

bool has_type_suffix(const Operation &operation, ValueClass first_operand_class) noexcept {
  if (!has_type(opcode_info(operation.opcode).format)) return false;
  const DataType type = operation.type();
  return type.bits != 0 && type != unsuffixed_type(operation.opcode, first_operand_class);
}

bool accepts_class(const Operation &operation, ValueClass cls, const DataLayout &layout) noexcept {
  const auto &info = opcode_info(operation.opcode);
  const auto type = has_type(info.format) ? operation.type() : DataType{};
  const auto class_bits = 8 * size_of(cls);
  if (cls == ValueClass::None) return info.result_count != ResultCount::OneResult;
  else if (!info.result_classes[cls]) return false;
  else if (info.result_constraint == ResultConstraint::Pointer) return cls == pointer_class(layout);
  else if (info.result_constraint == ResultConstraint::Any || type.bits == 0) return true;
  else if (is_integer(cls) != (type.encoding != Encoding::Float)) return false;
  switch (info.result_constraint) {
  case ResultConstraint::Wider: return type.bits < class_bits;
  case ResultConstraint::Narrower: return type.bits > class_bits;
  case ResultConstraint::Any:
  case ResultConstraint::Pointer: break;
  }
  PEPP_UNREACHABLE();
}

bool accepts_type(const Operation &operation) noexcept {
  using namespace bits;
  const auto &info = opcode_info(operation.opcode);
  // The Alignment and Size formats hold no data type in properties, so accept without reading one.
  if (info.format == OperationFormat::Alignment || info.format == OperationFormat::Size) return true;
  const auto type = operation.unchecked_type();
  if (type.bits == 0) return none(info.encodings) || info.type_optional;
  return is_valid(type) && any(info.encodings & type.encoding);
}

} // namespace pepp::tc::tac
