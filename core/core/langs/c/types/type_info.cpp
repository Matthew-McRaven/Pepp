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
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Returns false for void and arrays of unknown size.
bool is_complete(TypeRef type) noexcept {
  if (const auto *array = std::get_if<const ArrayType *>(&type)) return (*array)->count.has_value();
  else return !is_void(type);
}

} // namespace

bool is_void(TypeRef type) noexcept {
  const auto *builtin = std::get_if<const BuiltinType *>(&type);
  return builtin && (*builtin)->kind == BuiltinKind::Void;
}

TypeInfo::TypeInfo(const DataLayout &layout, bts::ObjectArena &arena) : _pointer_spec(layout.ptr_t), _arena(arena) {}

std::size_t TypeInfo::QualifiedTypeHash::operator()(const QualifiedType &type) const noexcept {
  const auto [is_const, is_volatile, is_restrict] = type.qualifiers;
  const auto qualifier_bits = static_cast<std::size_t>(is_const) | (static_cast<std::size_t>(is_volatile) << 1) |
                              (static_cast<std::size_t>(is_restrict) << 2);
  return std::hash<TypeRef>{}(type.type) ^ qualifier_bits;
}

std::size_t TypeInfo::ArrayHash::operator()(const ArrayType &array) const noexcept {
  return QualifiedTypeHash{}(array.element) ^ (std::hash<std::optional<u64>>{}(array.count) << 3);
}

const PointerType *TypeInfo::pointer_to(QualifiedType pointee) {
  if (const auto entry = _pointers.find(pointee); entry != _pointers.end()) return entry->second;
  const auto *pointer_type = _arena.make<PointerType>(PointerType{pointee, _pointer_spec});
  return _pointers.emplace(pointee, pointer_type).first->second;
}

std::expected<const ArrayType *, ArrayTypeError> TypeInfo::array_of(QualifiedType element, std::optional<u64> count) {
  if (!is_complete(element.type)) return std::unexpected(ArrayTypeError::IncompleteElement);
  return intern({element, count});
}

std::expected<QualifiedType, TypeQualifierError> TypeInfo::qualify(QualifiedType type, TypeQualifiers added) {
  if (const auto *array = std::get_if<const ArrayType *>(&type.type)) {
    const auto element = qualify((*array)->element, added);
    if (!element) return element;
    return QualifiedType{intern({*element, (*array)->count}), {}};
  }
  const auto [is_const, is_volatile, is_restrict] = type.qualifiers;
  const TypeQualifiers qualifiers{is_const || added.is_const, is_volatile || added.is_volatile,
                                  is_restrict || added.is_restrict};
  // Every supported pointee is an object type, so C23 6.7.3p2 allows restrict on any pointer.
  if (qualifiers.is_restrict && !std::holds_alternative<const PointerType *>(type.type))
    return std::unexpected(TypeQualifierError::RestrictRequiresPointer);
  return QualifiedType{type.type, qualifiers};
}

const ArrayType *TypeInfo::intern(const ArrayType &array) {
  if (const auto entry = _arrays.find(array); entry != _arrays.end()) return entry->second;
  const auto *array_type = _arena.make<ArrayType>(array);
  return _arrays.emplace(array, array_type).first->second;
}

} // namespace pepp::tc::c
