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
#include <string>
#include <string_view>
#include "core/compile/ir_tac/value_class.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {

// How an operation interprets a value's bits, as DW_AT_encoding does for a DWARF base type. Bits has no signedness.
enum class Encoding : u8 { Bits = 1 << 0, Signed = 1 << 1, Unsigned = 1 << 2, Float = 1 << 3 };
consteval void is_bitflags(Encoding);

// The width and encoding of a value (e.g., i32, s16, f64).
struct DataType {
  // Keep every default zero, since Operation copies a default DataType into its unused bytes.
  Encoding encoding{};
  // 0 if there is no data type.
  u8 bits = 0;
  bool operator==(const DataType &) const = default;
};

// Returns the text form of the type (e.g., i32, s16), or an empty string for a type with no encoding or several.
std::string to_string(DataType type);
// Returns true for an integer type of 8, 16, 32 or 64 bits, and for f32 and f64.
bool is_valid(DataType type) noexcept;
// Returns the data type read from the text (e.g., s16), or nullopt for other text and types failing is_valid().
std::optional<DataType> find_data_type(std::string_view text) noexcept;

// Returns the class whose width and integer or floating-point domain match the type, or nullopt if none does.
std::optional<ValueClass> value_class(DataType type) noexcept;
// Returns the Bits or Float type as wide as the class, the inverse of value_class().
DataType data_type_of(ValueClass cls) noexcept;
// Returns the signless integer type as wide as a pointer.
DataType pointer_type(const DataLayout &layout);

// Returns the class of a temporary holding a value of the type. An integer narrower than int takes int's class under
// the layout. Returns nullopt for 0 bits, and for any other type with no class of its width.
std::optional<ValueClass> promoted_class(DataType type, const DataLayout &layout) noexcept;
// Returns the size in bytes of promoted_class(). Callers must pass a type with a class.
u32 promoted_size(DataType type, const DataLayout &layout);

} // namespace pepp::tc::tac
