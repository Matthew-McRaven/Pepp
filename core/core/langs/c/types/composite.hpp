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
#include <vector>
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

class BuiltinTypes;

// Returns the composite of two compatible types (C23 6.2.7p3), or nullopt if the types are incompatible (C23 6.2.7p1,
// 6.7.3p11, 6.7.6.1p2, 6.7.6.2p6, 6.7.6.3p14).
std::optional<QualifiedType> composite_type(QualifiedType lhs, QualifiedType rhs, TypeTable &types,
                                            const BuiltinTypes &builtins);

// Returns true if the types are compatible (C23 6.2.7p1). Builds the composite type, so it may add to the TypeTable.
bool are_compatible(TypeRef lhs, TypeRef rhs, TypeTable &types, const BuiltinTypes &builtins);

// Returns true if the types are compatible, where a difference in qualifiers makes them incompatible (C23 6.7.3p11).
bool are_compatible(QualifiedType lhs, QualifiedType rhs, TypeTable &types, const BuiltinTypes &builtins);

// Returns true unless the layouts of two complete records differ (e.g., by #pragma pack), which GCC treats as
// incompatible.
bool have_equal_layouts(const RecordType &lhs, const RecordType &rhs) noexcept;

// Returns true if the members of two structures, or of two unions, correspond one to one. Paired members need equal
// names, bit-field widths and specified alignments. Anonymous members need equal qualifiers and the same
// struct-or-union, equal layouts, and corresponding nested members. Other pairs need types accepted by the caller's
// predicate. Structures also require the same member order (C23 6.2.7p1).
template <class TypeRelation>
bool have_corresponding_members(StructOrUnion kind, std::span<const Member> lhs, std::span<const Member> rhs,
                                TypeRelation related) {
  const auto correspond = [&](const Member &left, const Member &right) {
    if (left.name != right.name || left.width != right.width || left.alignment != right.alignment) return false;
    else if (!left.is_anonymous()) return related(left.type, right.type);
    const auto *left_record = std::get<const RecordType *>(left.type.type);
    const auto *right_record = std::get<const RecordType *>(right.type.type);
    return left.type.qualifiers == right.type.qualifiers && left_record->kind() == right_record->kind() &&
           have_equal_layouts(*left_record, *right_record) &&
           have_corresponding_members(left_record->kind(), left_record->members(), right_record->members(), related);
  };
  if (lhs.size() != rhs.size()) return false;
  else if (kind == StructOrUnion::Struct) return std::ranges::equal(lhs, rhs, correspond);
  else {
    // Use each right member once, since two unnamed bit-fields of one type and width would otherwise match the same
    // one.
    std::vector<bool> is_used(rhs.size());
    return std::ranges::all_of(lhs, [&](const Member &left) {
      std::size_t i = 0;
      while (i < rhs.size() && (is_used[i] || !correspond(left, rhs[i]))) ++i;
      if (i == rhs.size()) return false;
      is_used[i] = true;
      return true;
    });
  }
}

} // namespace pepp::tc::c
