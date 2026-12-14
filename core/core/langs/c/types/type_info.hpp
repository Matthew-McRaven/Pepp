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
#include <unordered_map>
#include <variant>
#include "core/langs/c/data_layout.hpp"

namespace pepp::bts {
class ObjectArena;
}

namespace pepp::tc::c {

struct BitIntType;
struct BuiltinType;
struct PointerType;

using TypeRef = std::variant<const BuiltinType *, const BitIntType *, const PointerType *>;

struct TypeQualifiers {
  bool is_const = false;
  bool is_volatile = false;
  bool is_restrict = false;

  bool operator==(const TypeQualifiers &) const = default;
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

enum class TypeQualifierError : u8 { RestrictRequiresPointer };

std::expected<QualifiedType, TypeQualifierError> qualify(TypeRef type, TypeQualifiers qualifiers) noexcept;

class TypeInfo {
public:
  TypeInfo(const DataLayout &layout, bts::ObjectArena &arena);
  TypeInfo(const TypeInfo &) = delete;
  TypeInfo &operator=(const TypeInfo &) = delete;

  // Intern a pointer to a type from this compilation. The descriptor lives until arena reset.
  const PointerType *pointer_to(QualifiedType pointee);

private:
  struct PointeeHash {
    std::size_t operator()(const QualifiedType &pointee) const noexcept;
  };

  TypeSpec _pointer_spec;
  bts::ObjectArena &_arena;
  std::unordered_map<QualifiedType, const PointerType *, PointeeHash> _pointers;
};

} // namespace pepp::tc::c
