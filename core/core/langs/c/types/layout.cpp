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
#include <variant>
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// Returns the maximum value of the target's size_t.
u64 max_size(const DataLayout &layout) noexcept { return bits::mask(layout.int_spec(layout.size_type).size); }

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

} // namespace

std::expected<ObjectLayout, LayoutError> object_layout(TypeRef type, const DataLayout &layout) noexcept {
  return std::visit([&](const auto *alternative) { return layout_of(*alternative, layout); }, type);
}

} // namespace pepp::tc::c
