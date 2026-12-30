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
#include <algorithm>
#include <bit>
#include <stdexcept>
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::c {

namespace {

// A range of bytes in a record.
struct ByteRange {
  u64 offset;
  u64 size;
};

// A range of bits in a record, counted in allocation order.
struct BitRange {
  u64 start;
  u64 width;
};

ByteRange bytes_of(BitRange range) noexcept {
  const u64 first_byte = range.start / 8;
  return {first_byte, bits::ceil_div(range.start + range.width, 8) - first_byte};
}

// Returns the access to some bytes for one part of a bit-field. Callers must pass a power-of-two number of bytes.
BitFieldAccess bit_field_access(ByteRange bytes, BitRange part, BitRange field, const ObjectAccess &declared,
                                const DataLayout &layout) {
  const u64 value_position = bit_position(part.start - field.start, part.width, field.width, layout);
  const bool has_sign_bit = value_position + part.width == field.width;
  const tac::DataType load{has_sign_bit ? declared.load.encoding : tac::Encoding::Unsigned,
                           static_cast<u8>(8 * bytes.size)};
  const ObjectLayout storage_layout{bytes.size, static_cast<u32>(std::min<u64>(bytes.size, layout.max_align))};
  const u64 position = bit_position(part.start - 8 * bytes.offset, part.width, load.bits, layout);
  return BitFieldAccess{.storage = {tac::promoted_class(load, layout).value(), storage_layout, load},
                        .storage_offset = bytes.offset,
                        .bit_position = static_cast<u16>(position),
                        .value_position = static_cast<u16>(value_position),
                        .width = static_cast<u16>(part.width)};
}

} // namespace

ObjectLayout complete_object_layout(TypeRef type, const DataLayout &layout) {
  const auto ret = object_layout(type, layout);
  if (!ret) throw std::logic_error("complete_object_layout: the type has no layout");
  return *ret;
}

std::optional<tac::ValueClass> value_class_of(TypeRef type, const DataLayout &layout) noexcept {
  // nullptr_t has the size and alignment of a pointer to a character type (C23 7.21.2p3).
  if (is_pointer(type) || is_nullptr_t(type)) return tac::pointer_class(layout);
  const auto traits = integer_traits(type);
  const auto size = object_layout(type, layout);
  if (!traits || !size) return std::nullopt;
  // A type of rank at most int holds a value extended to the class of int, since the integer promotions widen it before
  // any arithmetic (C23 6.3.1.1p2).
  else if (has_rank_at_most_int(type)) return tac::integer_class(layout, IntKind::Int);
  // Reject a _BitInt with padding bits, since each operation would need an extension.
  else if (traits->width != 8 * size->size) return std::nullopt;
  // Reject a _BitInt narrower than int (e.g., _BitInt(8)). C23 does not promote it, and the IL holds every value
  // narrower than int in the class of int.
  else if (size->size < layout.int_t.size) return std::nullopt;
  else return tac::integer_class(static_cast<u8>(size->size));
}

std::optional<IntegerTraits> integer_or_pointer_traits(TypeRef type, const DataLayout &layout) noexcept {
  if (!is_pointer(type) && !is_nullptr_t(type)) return integer_traits(type);
  const auto size = object_layout(type, layout);
  if (!size) return std::nullopt;
  return IntegerTraits{static_cast<u16>(8 * size->size), false};
}

tac::DataType integer_data_type(bool is_signed, u8 bits) noexcept {
  return {is_signed ? tac::Encoding::Signed : tac::Encoding::Unsigned, bits};
}

tac::MemFlags memory_flags(const TypeQualifiers &qualifiers) noexcept {
  return qualifiers.is_volatile ? tac::MemFlags::Volatile : tac::MemFlags{};
}

std::optional<tac::DataType> sub_word_type(const ObjectAccess &access) noexcept {
  if (access.load.bits >= 8 * tac::size_of(access.cls)) return std::nullopt;
  return access.load;
}

tac::DataType abi_type(const ObjectAccess &access) noexcept {
  return sub_word_type(access).value_or(tac::data_type_of(access.cls));
}

std::optional<ObjectAccess> object_access(TypeRef type, const DataLayout &layout) noexcept {
  const auto cls = value_class_of(type, layout);
  const auto size = object_layout(type, layout);
  if (!cls || !size) return std::nullopt;
  const auto traits = integer_traits(type);
  return ObjectAccess{*cls, *size, integer_data_type(traits && traits->is_signed, static_cast<u8>(8 * size->size))};
}

std::vector<BitFieldAccess> bit_field_accesses(const Member &member, const DataLayout &layout) {
  if (!member.width) throw std::logic_error("bit_field_accesses: the member is not a bit-field");
  const auto declared = object_access(member.type.type, layout);
  if (!declared) return {};
  const BitRange field{data_bit_offset(member), *member.width};
  const ByteRange bytes = bytes_of(field);
  if (std::has_single_bit(bytes.size)) return {bit_field_access(bytes, field, field, *declared, layout)};

  // Split after the largest power-of-two number of bytes. The accesses may overlap (e.g., 4 and 4 bytes for 7).
  const u64 first_size = std::bit_floor(bytes.size), second_size = std::bit_ceil(bytes.size - first_size);
  const u64 boundary = 8 * (bytes.offset + first_size), first_width = boundary - field.start;
  return {bit_field_access({bytes.offset, first_size}, {field.start, first_width}, field, *declared, layout),
          bit_field_access({bytes.offset + bytes.size - second_size, second_size},
                           {boundary, field.width - first_width}, field, *declared, layout)};
}

} // namespace pepp::tc::c
