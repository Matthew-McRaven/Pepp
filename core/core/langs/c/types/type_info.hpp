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

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <unordered_map>
#include <variant>
#include "core/langs/c/data_layout.hpp"

namespace pepp::bts {
class ObjectArena;
}

namespace pepp::tc::c {

struct ArrayType;
struct BitIntType;
struct BuiltinType;
enum class BuiltinKind : u8;
struct FunctionType;
struct PointerType;

using TypeRef =
    std::variant<const BuiltinType *, const BitIntType *, const PointerType *, const ArrayType *, const FunctionType *>;

struct TypeQualifiers {
  bool is_const = false;
  bool is_volatile = false;
  bool is_restrict = false;

  bool operator==(const TypeQualifiers &) const = default;

  // Returns true if every qualifier set in the argument is also set in this.
  bool includes(const TypeQualifiers &other) const noexcept {
    return (is_const || !other.is_const) && (is_volatile || !other.is_volatile) && (is_restrict || !other.is_restrict);
  }
};

// A type reference with qualifiers on its outermost level.
struct QualifiedType {
  TypeRef type;
  TypeQualifiers qualifiers;

  bool operator==(const QualifiedType &) const = default;
};

struct PointerType {
  QualifiedType pointee;
  TypeSpec spec;
};

struct ArrayType {
  // The element carries the array's qualifiers (C23 6.2.5p31).
  QualifiedType element;
  // Unset for an incomplete array.
  std::optional<u64> count;

  bool operator==(const ArrayType &) const = default;
};

// A function type's prototype form. None is () before C23.
enum class Prototype : u8 { None, Fixed, Variadic };

struct FunctionType {
  // Unqualified (C23 6.7.6.3p4).
  TypeRef result;
  // Parameter types after adjustment and without qualifiers, as compared by C23 6.7.6.3p14. The long arena owns the
  // array.
  std::span<const TypeRef> parameters;
  Prototype prototype;

  bool operator==(const FunctionType &other) const noexcept;
};

enum class TypeQualifierError : u8 { RestrictRequiresPointer, QualifiedFunction };
enum class ArrayTypeError : u8 { IncompleteElement, FunctionElement };
enum class FunctionTypeError : u8 { ArrayOrFunctionResult };

// Returns false for TypeRef{}, the absent type.
bool is_builtin(TypeRef type, BuiltinKind kind) noexcept;
bool is_void(TypeRef type) noexcept;
bool is_bool(TypeRef type) noexcept;
bool is_nullptr_t(TypeRef type) noexcept;
bool is_function(TypeRef type) noexcept;
bool is_pointer(TypeRef type) noexcept;
bool is_array(TypeRef type) noexcept;
// Returns the qualified type a pointer points to, or null for any other type.
const QualifiedType *pointee_of(TypeRef type) noexcept;
// Returns true if the type is a pointer to void, qualified or not.
bool is_void_pointer(TypeRef type) noexcept;
// Returns true if the type is a pointer to an object type, which includes void (C23 6.2.5p23).
bool is_object_pointer(TypeRef type) noexcept;
// Returns true unless the type is void, a function, or an array of unknown size.
bool is_complete_object(TypeRef type) noexcept;

class TypeInfo {
public:
  TypeInfo(const DataLayout &layout, bts::ObjectArena &arena);
  TypeInfo(const TypeInfo &) = delete;
  TypeInfo &operator=(const TypeInfo &) = delete;

  // Intern a pointer to a type from this compilation. The descriptor lives until arena reset.
  const PointerType *pointer_to(QualifiedType pointee);
  // Intern an array type. Pass nullopt if its size is unknown. The descriptor lives until arena reset.
  std::expected<const ArrayType *, ArrayTypeError> array_of(QualifiedType element, std::optional<u64> count);
  // Intern a function type, dropping the result's qualifiers. The descriptor lives until arena reset.
  std::expected<const FunctionType *, FunctionTypeError>
  function_of(QualifiedType result, std::span<const TypeRef> parameters, Prototype prototype);
  // Returns the pointer type that replaces an array or function type, or nullopt otherwise (C23 6.3.2.1p3, p4).
  std::optional<TypeRef> decayed_type(TypeRef type);
  // Returns a parameter's adjusted type. A pointer replaces an array or function type (C23 6.7.6.3p6, p7).
  QualifiedType adjust_parameter(QualifiedType type);
  // For an array, qualify the element (C23 6.7.3p10).
  std::expected<QualifiedType, TypeQualifierError> qualify(QualifiedType type, TypeQualifiers added);
  // Returns the type with its qualifiers removed. For an array, remove the element's qualifiers (C23 6.2.5p31).
  QualifiedType unqualified(QualifiedType type);

private:
  struct QualifiedTypeHash {
    std::size_t operator()(const QualifiedType &type) const noexcept;
  };
  struct ArrayHash {
    std::size_t operator()(const ArrayType &array) const noexcept;
  };
  struct FunctionHash {
    std::size_t operator()(const FunctionType &function) const noexcept;
  };

  TypeSpec _pointer_spec;
  bts::ObjectArena &_arena;
  std::unordered_map<QualifiedType, const PointerType *, QualifiedTypeHash> _pointers;
  std::unordered_map<ArrayType, const ArrayType *, ArrayHash> _arrays;
  std::unordered_map<FunctionType, const FunctionType *, FunctionHash> _functions;
};

} // namespace pepp::tc::c
