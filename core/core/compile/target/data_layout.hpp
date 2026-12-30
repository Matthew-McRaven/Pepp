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
#include <string_view>
#include "core/architectures.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/order.hpp"

namespace pepp::tc {

// DataLayout::to_unsigned() needs each unsigned type directly after its signed type.
enum class IntKind : u8 {
  SChar,
  UChar,
  Short,
  UShort,
  Int,
  UInt,
  Long,
  ULong,
  LLong,
  ULLong,
};

// The size and alignment of a scalar type, in bytes.
struct PrimitiveSpec {
  u8 size;
  u8 align;
  bool operator==(const PrimitiveSpec &) const = default;
};

// The size and alignment of an object, in bytes.
struct ObjectLayout {
  u64 size = 0;
  u32 align = 1;
  bool operator==(const ObjectLayout &) const = default;
};

// The ABI layout for one C target.
struct DataLayout {
  std::string_view name;
  Architecture arch;
  bits::Order byte_order;
  // The alignment of max_align_t, in bytes. It may exceed the alignment of every scalar type (e.g., on RV32).
  u8 max_align;
  // The largest extended alignment accepted, in bytes. C23 6.2.8p4 leaves the set of alignments to the implementation.
  u32 max_extended_align;

  PrimitiveSpec bool_t;
  PrimitiveSpec char_t;
  PrimitiveSpec short_t;
  PrimitiveSpec int_t;
  PrimitiveSpec long_t;
  PrimitiveSpec llong_t;
  PrimitiveSpec float_t;
  PrimitiveSpec double_t;
  PrimitiveSpec ldouble_t;
  // Segmented targets (e.g., Pep/X) will replace ptr_t with MemoryModel, AddrSpace, and PointerSpec.
  PrimitiveSpec ptr_t;
  // In bytes. The caller replaces a larger argument by the address of a copy.
  u32 max_by_value_size;

  IntKind size_type;
  IntKind ptrdiff_type;
  IntKind intmax_type;
  IntKind uintmax_type;
  IntKind wchar_type;

  PrimitiveSpec int_spec(IntKind kind) const noexcept;
  bool passes_by_reference(const ObjectLayout &argument) const noexcept { return argument.size > max_by_value_size; }
  static bool is_signed(IntKind kind) noexcept;
  static IntKind to_unsigned(IntKind kind) noexcept;
  u64 max_value(IntKind kind) const noexcept;
  // Returns the type chosen by GCC's newlib-stdint.h for intN_t and int_leastN_t of 1, 2, 4 or 8 bytes.
  IntKind exact_width_type(u8 bytes) const noexcept;
  // Returns the type chosen by GCC's newlib-stdint.h for int_fastN_t of 1, 2, 4 or 8 bytes.
  IntKind fastest_type(u8 bytes) const noexcept;
};

DataLayout pep10_data_layout() noexcept;
DataLayout rv32_data_layout() noexcept;

// Returns the layout for a target name (e.g., pep10), or nullopt if there is none.
std::optional<DataLayout> find_data_layout(std::string_view name) noexcept;
// Returns the target name (e.g., pep10), or an empty string if the layout has none.
std::string_view data_layout_name(const DataLayout &layout) noexcept;

} // namespace pepp::tc
