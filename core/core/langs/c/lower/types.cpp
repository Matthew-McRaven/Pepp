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

#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

std::optional<ssa::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept {
  if (is_pointer(type)) return ssa::pointer_class(layout);
  const auto traits = integer_traits(type);
  const auto size = object_layout(type, layout);
  if (!traits || !size) return std::nullopt;
  // bool and the character types use i16 and hold a value extended from their width. Integer promotion widens them
  // before any arithmetic (C23 6.3.1.1p2).
  else if (is_bool(type) || is_character(type)) return ssa::ValueClass::I16;
  // Reject a _BitInt with padding bits, since each operation would need an extension.
  else if (traits->width != 8 * size->size) return std::nullopt;
  // integer_class() rejects _BitInt(8), which has no class, since C23 does not promote it.
  else return ssa::integer_class(static_cast<u8>(size->size));
}

ssa::DataType integer_data_type(bool is_signed, u8 bits) noexcept {
  return {is_signed ? ssa::Encoding::Signed : ssa::Encoding::Unsigned, bits};
}

std::optional<ssa::DataType> sub_word_type(const ObjectAccess &access) noexcept {
  if (access.load.bits >= 8 * ssa::size_of(access.cls)) return std::nullopt;
  return access.load;
}

ssa::DataType abi_type(const ObjectAccess &access) noexcept {
  return sub_word_type(access).value_or(ssa::data_type_of(access.cls));
}

std::optional<ObjectAccess> object_access(TypeRef type, const DataLayout &layout) noexcept {
  const auto cls = value_class_of(type, layout);
  const auto size = object_layout(type, layout);
  if (!cls || !size) return std::nullopt;
  const auto traits = integer_traits(type);
  return ObjectAccess{*cls, *size, integer_data_type(traits && traits->is_signed, static_cast<u8>(8 * size->size))};
}

} // namespace pepp::tc::c
