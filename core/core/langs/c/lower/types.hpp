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
#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/operation.hpp"
#include "core/compile/ssa/signature.hpp"
#include "core/compile/ssa/value_class.hpp"
#include "core/langs/c/data_layout.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// Returns the class of a temporary holding a pointer, nullptr_t or an integer type with no padding bits (e.g., int), or
// nullopt for any other type (e.g., double). _Bool, the character types and any other integer of rank at most int
// (e.g., short) take the class of int. A _BitInt narrower than int or with padding bits has no class.
std::optional<ssa::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept;

// Returns the width and signedness of an integer, pointer or nullptr_t type, or nullopt for any other type. A pointer
// and nullptr_t are unsigned.
std::optional<IntegerTraits> integer_or_pointer_traits(TypeRef type, const DataLayout &layout) noexcept;

// Returns the signed or unsigned data type of the given width (e.g., s8, u16).
ssa::DataType integer_data_type(bool is_signed, u8 bits) noexcept;

// Returns Volatile for an access through an lvalue of volatile-qualified type (C23 5.1.2.3p2), otherwise no flags. The
// abstract machine evaluates an expression referring to such an object strictly (C23 6.7.3p8).
ssa::MemFlags memory_flags(const TypeQualifiers &qualifiers) noexcept;

// The value class and memory layout of an access to a scalar object (C23 3.1).
struct ObjectAccess {
  ssa::ValueClass cls;
  ObjectLayout layout;
  // The type of the object in memory, signed or unsigned like the object. A pointer is unsigned. A Load uses it only
  // when narrower than the class.
  ssa::DataType load;
};

// Returns the load type of an object narrower than its class (e.g., s8 for signed char), or nullopt otherwise.
std::optional<ssa::DataType> sub_word_type(const ObjectAccess &access) noexcept;

// Returns the type of a parameter or result in a signature: the load type of a sub-word object, otherwise the type of
// its class.
ssa::DataType abi_type(const ObjectAccess &access) noexcept;

// Returns the access of an object whose type is a pointer or an integer with a value class, or nullopt for any other
// type.
std::optional<ObjectAccess> object_access(TypeRef type, const DataLayout &layout) noexcept;

// Returns the signature type of a parameter or result, or nullopt if the type has no value class. Returns zero bits for
// void.
std::optional<ssa::AbiParam> abi_param(TypeRef type, const DataLayout &layout) noexcept;

// The parameter and result types of a function's signature.
struct FunctionInfo {
  std::vector<ssa::AbiParam> params;
  ssa::AbiParam result;
};

// Returns the signature of a call or definition of the function type, or nullopt if a parameter or the result has no
// value class.
std::optional<FunctionInfo> arrange_free_function_type(const FunctionType &type, const DataLayout &layout);

} // namespace pepp::tc::c
