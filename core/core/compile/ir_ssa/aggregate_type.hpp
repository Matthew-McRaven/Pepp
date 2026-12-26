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
#pragma once

#include <optional>
#include <span>
#include <variant>
#include "core/compile/ir_ssa/data_type.hpp"
#include "core/compile/ir_ssa/ref.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/ds/hashed_string_pool.hpp"

namespace pepp::tc::ssa {

struct Field {
  // A DataType here has Bits or Float encoding.
  std::variant<DataType, TypeID> type;
  // The number of elements, 1 for a field that is not an array.
  u32 count = 1;
};

// The size and alignment of an object, in bytes.
struct ObjectLayout {
  u32 size = 0;
  u32 align = 1;
  bool operator==(const ObjectLayout &) const = default;
};

// A structure type of the Module.
struct AggregateType {
  bts::StringID name;
  // Allocate them from the Module's arena.
  std::span<Field> fields;
  // The minimum alignment in bytes, a power of two.
  u32 declared_alignment = 1;
  // The layout on the Module's target.
  ObjectLayout layout;
};

// Places each field at a multiple of its alignment, and pads the size to a multiple of the largest alignment, declared
// or of a field. Returns nullopt if the size does not fit in a u32. The table must hold the type of every TypeID in a
// field.
std::optional<ObjectLayout> object_layout(const AggregateType &type, std::span<const AggregateType> types,
                                          const DataLayout &layout);

} // namespace pepp::tc::ssa
