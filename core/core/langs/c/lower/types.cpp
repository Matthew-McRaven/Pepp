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

// Returns a power-of-two range inside the record that covers the bytes, or nullopt if none does. Prefers an aligned
// range no larger than the limit.
std::optional<ByteRange> covering_range(ByteRange bytes, u64 size_limit, u64 record_size, u8 max_align) noexcept {
  const u64 end = bytes.offset + bytes.size;
  const u64 narrowest = std::bit_ceil(bytes.size);
  for (u64 size = narrowest; size <= size_limit; size *= 2) {
    const u64 offset = bits::align_down(bytes.offset, std::min<u64>(size, max_align));
    if (end <= offset + size && offset + size <= record_size) return ByteRange{offset, size};
  }
  if (narrowest > record_size) return std::nullopt;
  return ByteRange{std::min(bytes.offset, record_size - narrowest), narrowest};
}

// A range of bits in a record, counted in allocation order.
struct BitRange {
  u64 start;
  u64 width;
};

ByteRange bytes_of(BitRange range) noexcept {
  const u64 first_byte = range.start / 8;
  return {first_byte, bits::ceil_div(range.start + range.width, 8) - first_byte};
}

// Returns an access inside the record covering part of a bit-field, or nullopt if no loadable power-of-two size fits.
std::optional<BitFieldAccess> covering_access(BitRange part, BitRange field, const ObjectAccess &declared,
                                              u64 record_size, const DataLayout &layout) {
  const auto range = covering_range(bytes_of(part), declared.layout.size, record_size, layout.max_align);
  if (!range) return std::nullopt;
  const u64 value_position = bit_position(part.start - field.start, part.width, field.width, layout);
  const bool has_sign_bit = value_position + part.width == field.width;
  const tac::DataType load{has_sign_bit ? declared.load.encoding : tac::Encoding::Unsigned,
                           static_cast<u8>(8 * range->size)};
  // Under #pragma pack, a bit-field can span 9 bytes, and no value class holds the 16 bytes covering them.
  const auto cls = tac::promoted_class(load, layout);
  if (!cls) return std::nullopt;
  const ObjectLayout storage_layout{range->size, static_cast<u32>(std::min<u64>(range->size, layout.max_align))};
  const u64 position = bit_position(part.start - 8 * range->offset, part.width, load.bits, layout);
  return BitFieldAccess{.storage = {*cls, storage_layout, load},
                        .storage_offset = range->offset,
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

std::vector<BitFieldAccess> bit_field_accesses(const RecordType &record, const Member &member,
                                               const DataLayout &layout) {
  if (!member.width) throw std::logic_error("bit_field_accesses: the member is not a bit-field");
  const auto declared = object_access(member.type.type, layout);
  if (!declared) return {};
  const BitRange field{data_bit_offset(member), *member.width};
  const u64 record_size = record.layout().size;
  if (const auto whole = covering_access(field, field, *declared, record_size, layout)) return {*whole};

  // Split the bit-field after its largest power-of-two number of bytes (e.g., 6 bytes into 4 and 2).
  const ByteRange bytes = bytes_of(field);
  const u64 boundary = 8 * (bytes.offset + std::bit_floor(bytes.size));
  const u64 first_width = boundary - field.start;
  std::vector<BitFieldAccess> accesses;
  for (const BitRange part : {BitRange{field.start, first_width}, BitRange{boundary, field.width - first_width}}) {
    const auto access = covering_access(part, field, *declared, record_size, layout);
    if (!access) throw std::logic_error("bit_field_accesses: the bit-field needs more than two accesses");
    accesses.push_back(*access);
  }
  return accesses;
}

} // namespace pepp::tc::c
