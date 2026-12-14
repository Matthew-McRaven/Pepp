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

#include "core/langs/c/types/type_info.hpp"
#include <functional>
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::c {

std::expected<QualifiedType, TypeQualifierError> qualify(TypeRef type, TypeQualifiers qualifiers) noexcept {
  // C23 6.7.3 allows restrict on pointers to object types, including every supported pointee.
  if (qualifiers.is_restrict && !std::holds_alternative<const PointerType *>(type))
    return std::unexpected(TypeQualifierError::RestrictRequiresPointer);
  return QualifiedType{type, qualifiers};
}

TypeInfo::TypeInfo(const DataLayout &layout, bts::ObjectArena &arena) : _pointer_spec(layout.ptr_t), _arena(arena) {}

std::size_t TypeInfo::PointeeHash::operator()(const QualifiedType &pointee) const noexcept {
  const auto [is_const, is_volatile, is_restrict] = pointee.qualifiers;
  const auto qualifier_bits = static_cast<std::size_t>(is_const) | (static_cast<std::size_t>(is_volatile) << 1) |
                              (static_cast<std::size_t>(is_restrict) << 2);
  return std::hash<TypeRef>{}(pointee.type) ^ qualifier_bits;
}

const PointerType *TypeInfo::pointer_to(QualifiedType pointee) {
  if (const auto entry = _pointers.find(pointee); entry != _pointers.end()) return entry->second;
  const auto *pointer_type = _arena.make<PointerType>(PointerType{pointee, _pointer_spec});
  return _pointers.emplace(pointee, pointer_type).first->second;
}

} // namespace pepp::tc::c
