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

#include <optional>
#include <vector>
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/operation.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// Returns the layout of an object's type, which the parser has checked to be complete and at most SIZE_MAX bytes.
ObjectLayout complete_object_layout(TypeRef type, const DataLayout &layout);

// Returns the class of a temporary holding a pointer, nullptr_t or an integer type with no padding bits (e.g., int), or
// nullopt for any other type (e.g., double). _Bool, the character types and any other integer of rank at most int
// (e.g., short) take the class of int. A _BitInt narrower than int or with padding bits has no class.
std::optional<tac::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept;

// Returns the width and signedness of an integer, pointer or nullptr_t type, or nullopt for any other type. A pointer
// and nullptr_t are unsigned.
std::optional<IntegerTraits> integer_or_pointer_traits(TypeRef type, const DataLayout &layout) noexcept;

// Returns the signed or unsigned data type of the given width (e.g., s8, u16).
tac::DataType integer_data_type(bool is_signed, u8 bits) noexcept;

// Returns Volatile for an access through an lvalue of volatile-qualified type (C23 5.1.2.3p2), otherwise no flags. The
// abstract machine evaluates an expression referring to such an object strictly, and we count each load or store in the
// IL as an access (C23 6.7.3p8).
tac::MemFlags memory_flags(const TypeQualifiers &qualifiers) noexcept;

// The value class and memory layout of an access to a scalar object (C23 3.1).
struct ObjectAccess {
  tac::ValueClass cls;
  ObjectLayout layout;
  // The type of the object in memory, signed or unsigned like the object. A pointer is unsigned. A Load uses it only
  // when narrower than the class.
  tac::DataType load;
};

// Returns the load type of an object narrower than its class (e.g., s8 for signed char), or nullopt otherwise.
std::optional<tac::DataType> sub_word_type(const ObjectAccess &access) noexcept;

// Returns the type of a parameter or result in a signature: the load type of a sub-word object, otherwise the type of
// its class.
tac::DataType abi_type(const ObjectAccess &access) noexcept;

// Returns the access of an object whose type is a pointer or an integer with a value class, or nullopt for any other
// type.
std::optional<ObjectAccess> object_access(TypeRef type, const DataLayout &layout) noexcept;

// A load or store of a whole bit-field, or of one part.
struct BitFieldAccess {
  // Signed or unsigned like the bit-field for the part with the sign bit, otherwise unsigned.
  ObjectAccess storage;
  // In bytes from the start of the record.
  u64 storage_offset;
  // The distance in bits from the least significant bit of the loaded integer to that of the part.
  u16 bit_position;
  // The distance in bits from the least significant bit of the bit-field's value to that of the part.
  u16 value_position;
  u16 width;
};

// Returns the accesses of a bit-field inside its record, or none if its type has no value class. Returns two if no
// loadable power-of-two size fits (e.g., 20 bits in a 3-byte record).
std::vector<BitFieldAccess> bit_field_accesses(const RecordType &record, const Member &member,
                                               const DataLayout &layout);

} // namespace pepp::tc::c
