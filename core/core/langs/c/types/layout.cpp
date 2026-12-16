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
#include <cassert>
#include <optional>
#include <variant>
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// Returns the maximum value of the target's size_t.
u64 max_size(const DataLayout &layout) noexcept { return bits::mask(layout.int_spec(layout.size_type).size); }

// Returns the offset rounded up to a multiple of the alignment, or nullopt if the result exceeds the limit. The
// alignment must be a power of two.
std::optional<u64> checked_align_up(u64 offset, u8 align, u64 limit) noexcept {
  assert(std::has_single_bit(align));
  if (offset > bits::align_down(limit, align)) return std::nullopt;
  else return bits::align_up(offset, align);
}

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
  if (!type.count) return std::unexpected(LayoutError::Unsized);
  const auto element = object_layout(type.element.type, layout);
  if (!element) return element;
  else if (element->size != 0 && *type.count > max_size(layout) / element->size)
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

// Returns the size and alignment of a flexible array member, which has size 0 and its element's alignment (C23
// 6.7.2.1p20).
std::expected<ObjectLayout, LayoutError> flexible_member_layout(const ArrayType &array,
                                                                const DataLayout &layout) noexcept {
  const auto element = object_layout(array.element.type, layout);
  if (!element) return element;
  else return ObjectLayout{0, element->align};
}

} // namespace

std::expected<ObjectLayout, LayoutError> object_layout(TypeRef type, const DataLayout &layout) noexcept {
  return std::visit([&](const auto *alternative) { return layout_of(*alternative, layout); }, type);
}

std::expected<ObjectLayout, LayoutError> record_layout(TagTypeKind kind, std::span<Member> members,
                                                       const DataLayout &layout) noexcept {
  const u64 limit = max_size(layout);
  ObjectLayout result{0, 1};
  for (auto &member : members) {
    // The last member of a structure may be a flexible array member (C23 6.7.2.1p3).
    const bool is_flexible =
        kind == TagTypeKind::Struct && &member == &members.back() && is_incomplete_array(member.type.type);
    const auto object = is_flexible ? flexible_member_layout(*std::get<const ArrayType *>(member.type.type), layout)
                                    : object_layout(member.type.type, layout);
    if (!object) return object;
    result.align = std::max(result.align, object->align);
    // The members of a union overlap, each at offset 0 (C23 6.7.2.1p18).
    if (kind == TagTypeKind::Union) {
      member.offset = 0;
      result.size = std::max(result.size, object->size);
    } else {
      // The members of a structure follow in declaration order, each aligned for its type (C23 6.7.2.1p16, p17).
      const auto offset = checked_align_up(result.size, object->align, limit);
      if (!offset || object->size > limit - *offset) return std::unexpected(LayoutError::TooLarge);
      member.offset = *offset;
      result.size = *offset + object->size;
    }
  }
  // Arrays have no gaps between elements, so pad the size to a multiple of the largest alignment.
  const auto size = checked_align_up(result.size, result.align, limit);
  if (!size) return std::unexpected(LayoutError::TooLarge);
  result.size = *size;
  return result;
}

} // namespace pepp::tc::c
