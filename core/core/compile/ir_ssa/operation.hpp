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
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/op.hpp"
#include "core/compile/ir_ssa/predicate.hpp"

namespace pepp::tc::ssa {

// Stored in the third property byte of an Operation.
enum class MemFlags : u8 { Volatile = 1 << 0 };
consteval void is_bitflags(MemFlags);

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
  static constexpr Operation memory(Op op, DataType type, MemFlags flags) noexcept {
    Operation ret{op, type};
    ret.properties[2] = std::to_underlying(flags);
    return ret;
  }
  // The alignment is in bytes.
  static constexpr Operation alloc(u32 alignment) {
    if (!std::has_single_bit(alignment)) throw std::logic_error("Operation: the alignment is not a power of two");
    Operation ret{Op::Alloc};
    ret.properties[0] = static_cast<u8>(std::countr_zero(alignment));
    return ret;
  }
  // The size is in bytes.
  static constexpr Operation blit(u32 size) {
    if (size > max_size) throw std::logic_error("Operation: the size does not fit in three bytes");
    Operation ret{Op::Blit};
    ret.properties = {static_cast<u8>(size), static_cast<u8>(size >> 8), static_cast<u8>(size >> 16)};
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
  // The largest size in bytes that a blit encodes.
  static constexpr u32 max_size = (u32{1} << 24) - 1;
  // Returns the size in bytes.
  constexpr u32 size() const {
    if !consteval {
      if (op_info(op).format != OperationFormat::Size) throw std::logic_error("Operation: the Op has no size");
    }
    return u32{properties[0]} | u32{properties[1]} << 8 | u32{properties[2]} << 16;
  }
  constexpr MemFlags flags() const {
    if !consteval {
      if (op_info(op).format != OperationFormat::Memory)
        throw std::logic_error("Operation: the Op has no memory flags");
    }
    return static_cast<MemFlags>(properties[2]);
  }
  // Returns the data type without checking the OperationFormat. accepts_type() uses it to reject a data type on an
  // operation such as Add.
  constexpr DataType unchecked_type() const noexcept {
    return std::bit_cast<DataType>(std::array{properties[0], properties[1]});
  }

  bool operator==(const Operation &) const = default;
};

// Returns true for a volatile load or store, and false for any other operation.
bool is_volatile(const Operation &operation) noexcept;

// Returns true for an OpInfo::commutative operation, and for an eq, ne, o or uo cmp.
bool is_commutative(const Operation &operation) noexcept;

// Returns true if the operation's text form needs a data type suffix. If the data type is Bits or Float and as wide as
// a value class, returns false, since the operand classes already show it.
bool has_type_suffix(const Operation &operation) noexcept;

// Returns the data type implied by the first operand's class, for an operation written without a suffix. If the
// operation accepts no Bits or Float type, returns 0 bits.
DataType unsuffixed_type(Op op, ValueClass first_operand_class) noexcept;

// Returns true if an instruction of the operation may have the class. None passes unless OpInfo requires a result.
bool accepts_class(const Operation &operation, ValueClass cls, const c::DataLayout &layout) noexcept;

// Returns true if the data type passes is_valid() and has an encoding accepted by the operation. If the type is
// missing, returns true only if the operation takes no type or may omit it.
bool accepts_type(const Operation &operation) noexcept;

} // namespace pepp::tc::ssa
