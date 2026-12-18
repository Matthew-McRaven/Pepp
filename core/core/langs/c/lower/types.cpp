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
  // nullptr_t has the size and alignment of a pointer to a character type (C23 7.21.2p3).
  if (is_pointer(type) || is_nullptr_t(type)) return ssa::pointer_class(layout);
  const auto traits = integer_traits(type);
  const auto size = object_layout(type, layout);
  if (!traits || !size) return std::nullopt;
  // A type of rank at most int holds a value extended to the class of int, since the integer promotions widen it before
  // any arithmetic (C23 6.3.1.1p2).
  else if (has_rank_at_most_int(type)) return ssa::integer_class(layout, IntKind::Int);
  // Reject a _BitInt with padding bits, since each operation would need an extension.
  else if (traits->width != 8 * size->size) return std::nullopt;
  // Reject a _BitInt narrower than int (e.g., _BitInt(8)). C23 does not promote it, and the IL holds every value
  // narrower than int in the class of int.
  else if (size->size < layout.int_t.size) return std::nullopt;
  else return ssa::integer_class(static_cast<u8>(size->size));
}

std::optional<IntegerTraits> integer_or_pointer_traits(TypeRef type, const DataLayout &layout) noexcept {
  if (!is_pointer(type) && !is_nullptr_t(type)) return integer_traits(type);
  const auto size = object_layout(type, layout);
  if (!size) return std::nullopt;
  return IntegerTraits{static_cast<u16>(8 * size->size), false};
}

ssa::DataType integer_data_type(bool is_signed, u8 bits) noexcept {
  return {is_signed ? ssa::Encoding::Signed : ssa::Encoding::Unsigned, bits};
}

ssa::MemFlags memory_flags(const TypeQualifiers &qualifiers) noexcept {
  return qualifiers.is_volatile ? ssa::MemFlags::Volatile : ssa::MemFlags{};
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

std::optional<ssa::AbiParam> abi_param(TypeRef type, const DataLayout &layout) noexcept {
  if (is_void(type)) return ssa::AbiParam{};
  const auto access = object_access(type, layout);
  if (!access) return std::nullopt;
  return ssa::AbiParam{abi_type(*access)};
}

std::optional<FunctionInfo> arrange_free_function_type(const FunctionType &type, const DataLayout &layout) {
  const auto result = abi_param(type.result, layout);
  if (!result) return std::nullopt;
  FunctionInfo info{{}, *result};
  for (const TypeRef parameter : type.parameters) {
    const auto param = abi_param(parameter, layout);
    if (!param) return std::nullopt;
    info.params.push_back(*param);
  }
  return info;
}

} // namespace pepp::tc::c
