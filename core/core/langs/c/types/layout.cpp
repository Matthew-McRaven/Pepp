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
#include "core/langs/c/types/layout.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <optional>
#include <stdexcept>
#include <variant>
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

std::expected<ObjectLayout, LayoutError> layout_of(const BuiltinType &type, const DataLayout &) noexcept {
  if (type.kind == BuiltinKind::Void) return std::unexpected(LayoutError::Unsized);
  else return ObjectLayout{type.spec.size, type.spec.align};
}

// C23 leaves the layout of a bit-precise integer implementation-defined. We follow Clang's default target rule.
std::expected<ObjectLayout, LayoutError> layout_of(const BitIntType &type, const DataLayout &layout) noexcept {
  const u64 bytes = bits::ceil_div(type.width, 8);
  const auto align = static_cast<u8>(std::clamp<u64>(std::bit_ceil(bytes), 1, layout.max_align));
  return ObjectLayout{bits::round_up(bytes, align), align};
}

std::expected<ObjectLayout, LayoutError> layout_of(const PointerType &type, const DataLayout &) noexcept {
  return ObjectLayout{type.spec.size, type.spec.align};
}

std::expected<ObjectLayout, LayoutError> layout_of(const ArrayType &type, const DataLayout &layout) noexcept {
  if (type.is_variable) return std::unexpected(LayoutError::VariableSize);
  else if (!type.count) return std::unexpected(LayoutError::Unsized);
  const auto element = object_layout(type.element.type, layout);
  if (!element) return element;
  else if (element->size != 0 && *type.count > size_max(layout) / element->size)
    return std::unexpected(LayoutError::TooLarge);
  else return ObjectLayout{*type.count * element->size, element->align};
}

std::expected<ObjectLayout, LayoutError> layout_of(const FunctionType &, const DataLayout &) noexcept {
  return std::unexpected(LayoutError::Unsized);
}

std::expected<ObjectLayout, LayoutError> layout_of(const RecordType &type, const DataLayout &) noexcept {
  if (!type.is_complete()) return std::unexpected(LayoutError::Unsized);
  else return type.layout();
}

std::expected<ObjectLayout, LayoutError> layout_of(const EnumType &type, const DataLayout &layout) noexcept {
  if (!type.is_complete()) return std::unexpected(LayoutError::Unsized);
  else return layout_of(*type.underlying_type(), layout);
}

std::expected<ObjectLayout, LayoutError> layout_of(const TypedefType &type, const DataLayout &layout) noexcept {
  return object_layout(type.type.type, layout);
}

// Returns the size and alignment of an object type or an array of unknown size. The array has size 0 and its element's
// alignment, as a flexible array member does (C23 6.7.2.1p20).
std::expected<ObjectLayout, LayoutError> member_layout(TypeRef type, const DataLayout &layout) noexcept {
  if (!is_incomplete_array(type)) return object_layout(type, layout);
  const auto element = object_layout(std::get<const ArrayType *>(type)->element.type, layout);
  if (!element) return element;
  else return ObjectLayout{0, element->align};
}

} // namespace

u64 size_max(const DataLayout &layout) noexcept { return bits::mask(layout.int_spec(layout.size_type).size); }

std::expected<ObjectLayout, LayoutError> object_layout(TypeRef type, const DataLayout &layout) noexcept {
  return std::visit([&](const auto *alternative) { return layout_of(*alternative, layout); }, type);
}

std::optional<u64> pointee_size(TypeRef pointer_type, const DataLayout &layout) noexcept {
  const auto *pointee = pointee_of(pointer_type);
  if (!pointee) return std::nullopt;
  const auto pointee_layout = object_layout(pointee->type, layout);
  if (pointee_layout) return pointee_layout->size;
  else return std::nullopt;
}

u32 type_alignment(TypeRef type, const DataLayout &layout) noexcept {
  const auto element = object_layout(strip_array_types({type, {}}).type, layout);
  return element ? element->align : 0;
}

u64 bit_position(u64 distance, u64 width, u64 integer_bits, const DataLayout &layout) noexcept {
  return layout.byte_order == bits::Order::LittleEndian ? distance : integer_bits - distance - width;
}

u64 data_bit_offset(const Member &member, const DataLayout &layout) {
  const auto declared = object_layout(member.type.type, layout);
  if (!declared || !member.width) throw std::logic_error("data_bit_offset: the member is not a bit-field");
  return 8 * member.offset + bit_position(member.bit_position, *member.width, 8 * declared->size, layout);
}

std::expected<ObjectLayout, LayoutError> record_layout(StructOrUnion kind, std::span<Member> members,
                                                       const DataLayout &layout, u8 maximum_field_alignment) {
  const u64 limit = size_max(layout);
  // The loop measures offsets in bits, so cap the byte limit at the largest size whose bit count fits in u64.
  const u64 bit_limit = 8 * std::min(limit, std::numeric_limits<u64>::max() / 8);
  // In a structure, the next free bit. In a union, the width in bits of the widest member.
  u64 end = 0;
  u32 record_align = 1;
  for (auto &member : members) {
    const auto object = member_layout(member.type.type, layout);
    if (!object) return object;
    else if (object->size > bit_limit / 8) return std::unexpected(LayoutError::TooLarge);
    const u64 unit_bits = 8 * object->size;
    const u64 width = member.width ? *member.width : unit_bits;
    if (width > unit_bits) throw std::logic_error("record_layout: a bit-field is wider than its type");
    const u32 uncapped_align = std::max<u32>(object->align, member.alignment);
    // GCC exempts a zero-width bit-field from #pragma pack, so it aligns the next member to its declared alignment.
    const u32 align = maximum_field_alignment && member.width != 0
                          ? std::min<u32>(uncapped_align, maximum_field_alignment)
                          : uncapped_align;
    const u64 align_bits = 8 * align;
    // An unnamed bit-field adds no alignment to its record (RISC-V psABI, "Bit-Fields").
    if (!member.width || member.name) record_align = std::max(record_align, align);

    // The members of a union overlap, each at bit 0 (C23 6.7.2.1p18). The members of a structure follow in declaration
    // order (C23 6.7.2.1p17).
    u64 start = 0;
    if (kind == StructOrUnion::Struct) {
      // If an object of the member's type at the preceding alignment boundary cannot hold the member, it starts at the
      // next boundary. For a type aligned to its size, this moves a bit-field that would cross a boundary (RISC-V
      // psABI, "Bit-Fields"). A bit-field of width 0 always starts at a boundary, as a non-bit-field member does.
      const bool is_moved = width == 0 || end % align_bits + width > unit_bits;
      const auto next = is_moved ? bits::checked_align_up(end, align_bits, bit_limit) : end;
      if (!next || width > bit_limit - *next) return std::unexpected(LayoutError::TooLarge);
      start = *next;
    }
    member.offset = bits::align_down(start, align_bits) / 8;
    if (member.width && width != 0) {
      const u64 allocated = start - 8 * member.offset;
      member.bit_position = static_cast<u16>(bit_position(allocated, width, unit_bits, layout));
    }
    end = std::max(end, start + width);
  }
  // Arrays have no gaps between elements, so pad the size to a multiple of the record's alignment.
  const auto size = bits::checked_align_up(bits::ceil_div(end, 8), record_align, limit);
  if (!size) return std::unexpected(LayoutError::TooLarge);
  return ObjectLayout{*size, record_align};
}

} // namespace pepp::tc::c
