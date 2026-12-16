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
#pragma once

#include <array>
#include <bit>
#include <stdexcept>
#include <utility>
#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/op.hpp"
#include "core/compile/ssa/predicate.hpp"

namespace pepp::tc::ssa {

// An Op with the data required by its OperationFormat.
struct Operation {
  Op op;
  // Use type accessors to read these bytes. Interpretation depends on op.
  std::array<u8, 3> properties{};

  // The constructors store any predicate and data type, whatever the OperationFormat of the Op.
  constexpr Operation(Op op, Predicate predicate = Predicate::None, DataType type = {}) noexcept : op(op) {
    const auto bytes = std::bit_cast<std::array<u8, 2>>(type);
    properties = {bytes[0], bytes[1], std::to_underlying(predicate)};
  }
  constexpr Operation(Op op, DataType type) noexcept : Operation(op, Predicate::None, type) {}
  // The alignment is in bytes.
  static constexpr Operation alloc(u32 alignment) {
    if (!std::has_single_bit(alignment)) throw std::logic_error("Operation: the alignment is not a power of two");
    Operation ret{Op::Alloc};
    ret.properties[0] = static_cast<u8>(std::countr_zero(alignment));
    return ret;
  }

  // Constant evaluation skips the format checks, since op_info() is not constexpr.
  constexpr Predicate predicate() const {
    if !consteval {
      if (op_info(op).format != OperationFormat::Compare) throw std::logic_error("Operation: the Op has no predicate");
    }
    return static_cast<Predicate>(properties[2]);
  }
  constexpr DataType type() const {
    if !consteval {
      if (!has_type(op_info(op).format)) throw std::logic_error("Operation: the Op has no data type");
    }
    return unchecked_type();
  }
  // Returns the alignment in bytes.
  constexpr u32 alignment() const {
    if !consteval {
      if (op_info(op).format != OperationFormat::Alignment)
        throw std::logic_error("Operation: the Op has no alignment");
    }
    return u32{1} << properties[0];
  }
  // Returns the data type without checking the OperationFormat. accepts_type() uses it to reject a data type on an
  // operation such as Add.
  constexpr DataType unchecked_type() const noexcept {
    return std::bit_cast<DataType>(std::array{properties[0], properties[1]});
  }

  bool operator==(const Operation &) const = default;
};

// Returns the flags of an operation. For Cmp they come from the predicate and data type, and are empty if the predicate
// does not apply to the data type. Use this instead of op_info(...).flags, which holds none for Cmp.
OpFlags flags(const Operation &operation) noexcept;

// Returns true if the operation's text form needs a data type suffix. If the data type is Bits or Float and as wide as
// a value class, returns false, since the operand classes already show it.
bool has_type_suffix(const Operation &operation) noexcept;

// Returns the data type implied by the first operand's class, for an operation written without a suffix. If the
// operation accepts no Bits or Float type, returns 0 bits.
DataType unsuffixed_type(Op op, ValueClass first_operand_class) noexcept;

// Returns true if an instruction of the operation may have the class. An instruction's class is its result class, or
// I16 if it has no result. The class must be in the operation's result_classes. For a WiderOrEqual, Wider or Narrower
// constraint on an operation with a data type, the class must also be integer for an integer type and floating-point
// for a float type, and must satisfy the width comparison. A Pointer constraint instead requires the pointer class of
// the layout.
bool accepts_class(const Operation &operation, ValueClass cls, const c::DataLayout &layout) noexcept;

// Returns true if the data type passes is_valid() and has an encoding accepted by the operation. If the type is
// missing, returns true only if the operation takes no type or may omit it.
bool accepts_type(const Operation &operation) noexcept;

} // namespace pepp::tc::ssa
