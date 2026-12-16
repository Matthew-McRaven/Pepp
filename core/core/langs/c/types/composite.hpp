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
#include <optional>
#include <span>
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Returns the composite of two compatible types (C23 6.2.7p3), or nullopt if the types are incompatible (C23 6.2.7p1,
// 6.7.3p11, 6.7.6.1p2, 6.7.6.2p6, 6.7.6.3p14).
std::optional<QualifiedType> composite_type(QualifiedType lhs, QualifiedType rhs, TypeInfo &types,
                                            const BuiltinTypes &builtins);

// Returns true if the types are compatible (C23 6.2.7p1). Builds the composite type, so it may add types to the
// interner.
bool are_compatible(TypeRef lhs, TypeRef rhs, TypeInfo &types, const BuiltinTypes &builtins);

// Returns true if the types are compatible, where a difference in qualifiers makes them incompatible (C23 6.7.3p11).
bool are_compatible(QualifiedType lhs, QualifiedType rhs, TypeInfo &types, const BuiltinTypes &builtins);

// Returns true if the members of two structures, or of two unions, correspond one to one, with equal names and types
// accepted by the caller's predicate. Structures must also declare corresponding members in the same order
// (C23 6.2.7p1).
template <class TypeRelation>
bool have_corresponding_members(TagTypeKind kind, std::span<const Member> lhs, std::span<const Member> rhs,
                                TypeRelation related) {
  const auto correspond = [&](const Member &left, const Member &right) {
    return left.name == right.name && related(left.type, right.type);
  };
  if (lhs.size() != rhs.size()) return false;
  else if (kind == TagTypeKind::Struct) return std::ranges::equal(lhs, rhs, correspond);
  else
    return std::ranges::all_of(lhs, [&](const Member &left) {
      const auto right = std::ranges::find(rhs, left.name, &Member::name);
      return right != rhs.end() && correspond(left, *right);
    });
}

} // namespace pepp::tc::c
