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
#include "core/compile/ir_ssa/aggregate_type.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::ssa {

namespace {
// Returns the layout of a field's element. Lays out a data type as the narrowest C integer or floating type of at least
// its width.
ObjectLayout element_layout(const std::variant<DataType, TypeID> &element, std::span<const AggregateType> types,
                            const c::DataLayout &layout) {
  if (const auto *id = std::get_if<TypeID>(&element)) {
    if (!*id || id->value >= types.size()) throw std::logic_error("object_layout: a field has no type");
    return types[id->value].layout;
  }
  const DataType type = std::get<DataType>(element);
  if (type.encoding == Encoding::Float) {
    const c::TypeSpec spec = type.bits == 32 ? layout.float_t : layout.double_t;
    return {spec.size, spec.align};
  }
  c::TypeSpec spec = layout.llong_t;
  for (const c::TypeSpec narrower : {layout.long_t, layout.int_t, layout.short_t, layout.char_t})
    if (type.bits <= 8 * narrower.size) spec = narrower;
  return {spec.size, spec.align};
}
} // namespace

std::optional<ObjectLayout> object_layout(const AggregateType &type, std::span<const AggregateType> types,
                                          const c::DataLayout &layout) {
  constexpr u64 max_size = std::numeric_limits<u32>::max();
  u64 size = 0;
  u32 align = type.declared_alignment;
  for (const Field &field : type.fields) {
    const ObjectLayout element = element_layout(field.type, types, layout);
    align = std::max(align, element.align);
    size = bits::align_up(size, element.align) + u64{field.count} * element.size;
    if (size > max_size) return std::nullopt;
  }
  size = bits::align_up(size, align);
  if (size > max_size) return std::nullopt;
  return ObjectLayout{static_cast<u32>(size), align};
}

} // namespace pepp::tc::ssa
