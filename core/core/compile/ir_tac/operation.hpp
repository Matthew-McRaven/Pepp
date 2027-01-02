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

#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>
#include <utility>
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/predicate.hpp"

namespace pepp::tc::tac {

// Stored in the third property byte of an Operation.
enum class MemFlags : u8 { Volatile = 1 << 0 };
consteval void is_bitflags(MemFlags);

// An Opcode with the data required by its OperationFormat.
struct Operation {
  // The bits of properties holding a blit's size. The other two hold its alignment.
  static constexpr u32 size_bits = 22;

  Opcode opcode;
  // Use type accessors to read these bytes. Interpretation depends on opcode.
  std::array<u8, 3> properties{};

  // The constructors store any predicate and data type, whatever the OperationFormat of the Opcode.
  constexpr Operation(Opcode opcode, Predicate predicate = Predicate::None, DataType type = {}) noexcept
      : opcode(opcode) {
    const auto bytes = std::bit_cast<std::array<u8, 2>>(type);
    properties = {bytes[0], bytes[1], std::to_underlying(predicate)};
  }
  constexpr Operation(Opcode opcode, DataType type) noexcept : Operation(opcode, Predicate::None, type) {}
  static constexpr Operation memory(Opcode opcode, DataType type, MemFlags flags) noexcept {
    Operation ret{opcode, type};
    ret.properties[2] = std::to_underlying(flags);
    return ret;
  }
  // The alignment is in bytes.
  static constexpr Operation alloc(u32 alignment) {
    if (!std::has_single_bit(alignment)) throw std::logic_error("Operation: the alignment is not a power of two");
    Operation ret{Opcode::Alloc};
    ret.properties[0] = static_cast<u8>(std::countr_zero(alignment));
    return ret;
  }
  // The size and the alignment shared by both addresses are in bytes. Any alignment above 8 counts as 8.
  static constexpr Operation blit(u32 size, u32 alignment = 1) {
    if (size > max_size) throw std::logic_error("Operation: the size does not fit in 22 bits");
    else if (!std::has_single_bit(alignment)) throw std::logic_error("Operation: the alignment is not a power of two");
    const u32 bits = size | static_cast<u32>(std::min(std::countr_zero(alignment), 3)) << size_bits;
    Operation ret{Opcode::Blit};
    ret.properties = {static_cast<u8>(bits), static_cast<u8>(bits >> 8), static_cast<u8>(bits >> 16)};
    return ret;
  }

  // Constant evaluation skips the format checks, since opcode_info() is not constexpr.
  constexpr Predicate predicate() const {
    if !consteval {
      if (opcode_info(opcode).format != OperationFormat::Compare)
        throw std::logic_error("Operation: the Opcode has no predicate");
    }
    return static_cast<Predicate>(properties[2]);
  }
  constexpr DataType type() const {
    if !consteval {
      if (!has_type(opcode_info(opcode).format)) throw std::logic_error("Operation: the Opcode has no data type");
    }
    return unchecked_type();
  }
  // Returns the alignment in bytes.
  constexpr u32 alignment() const {
    if !consteval {
      if (const auto format = opcode_info(opcode).format;
          format != OperationFormat::Alignment && format != OperationFormat::Size)
        throw std::logic_error("Operation: the Opcode has no alignment");
    }
    return u32{1} << (opcode == Opcode::Blit ? properties[2] >> (size_bits - 16) : properties[0]);
  }
  // The largest size in bytes that a blit encodes.
  static constexpr u32 max_size = (u32{1} << size_bits) - 1;
  // Returns the size in bytes.
  constexpr u32 size() const {
    if !consteval {
      if (opcode_info(opcode).format != OperationFormat::Size)
        throw std::logic_error("Operation: the Opcode has no size");
    }
    return (u32{properties[0]} | u32{properties[1]} << 8 | u32{properties[2]} << 16) & max_size;
  }
  constexpr MemFlags flags() const {
    if !consteval {
      if (opcode_info(opcode).format != OperationFormat::Memory)
        throw std::logic_error("Operation: the Opcode has no memory flags");
    }
    return static_cast<MemFlags>(properties[2]);
  }
  // Skips the OperationFormat check, so accepts_type() can reject a data type on an operation such as Add.
  constexpr DataType unchecked_type() const noexcept {
    return std::bit_cast<DataType>(std::array{properties[0], properties[1]});
  }

  bool operator==(const Operation &) const = default;
};

// Returns true for a volatile load or store, and false for any other operation.
bool is_volatile(const Operation &operation) noexcept;

// Returns true for an OpcodeInfo::commutative operation, and for an eq, ne, o or uo cmp.
bool is_commutative(const Operation &operation) noexcept;

// Returns the data type of an operation written without a suffix, or 0 bits if the operation accepts no Bits or Float
// type.
DataType unsuffixed_type(Opcode opcode, ValueClass first_operand_class) noexcept;

// Returns true if the operation holds a data type other than its unsuffixed_type().
bool has_type_suffix(const Operation &operation, ValueClass first_operand_class) noexcept;

// Returns true if an instruction of the operation may have the class. None passes unless OpcodeInfo requires a result.
bool accepts_class(const Operation &operation, ValueClass cls, const DataLayout &layout) noexcept;

// Returns false for a type failing is_valid() or with an encoding the operation rejects. Returns true for alloc and
// blit, which hold no type. A missing type passes only if the operation takes none or may omit it.
bool accepts_type(const Operation &operation) noexcept;

} // namespace pepp::tc::tac
