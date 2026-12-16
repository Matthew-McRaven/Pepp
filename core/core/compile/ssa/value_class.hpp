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
#include "core/integers.h"
#include "core/langs/c/data_layout.hpp"
#include "core/macros.hpp"

namespace pepp::tc::ssa {

// The size and integer-or-floating kind of an IL value.
enum class ValueClass : u8 { I16, I32, I64, F32, F64 };

// A set of value classes. Each class is a named bool, which rows set with designated initializers. A bitflags enum
// would mirror ValueClass, and a FixedBitset is built from an unnamed integer mask.
struct ClassTable {
  bool i16, i32, i64, f32, f64;

  constexpr bool operator[](ValueClass cls) const noexcept {
    switch (cls) {
    case ValueClass::I16: return i16;
    case ValueClass::I32: return i32;
    case ValueClass::I64: return i64;
    case ValueClass::F32: return f32;
    case ValueClass::F64: return f64;
    }
    PEPP_UNREACHABLE();
  }
};

// Returns the size in bytes.
constexpr u8 size_of(ValueClass cls) noexcept {
  switch (cls) {
  case ValueClass::I16: return 2;
  case ValueClass::I32:
  case ValueClass::F32: return 4;
  case ValueClass::I64:
  case ValueClass::F64: return 8;
  }
  PEPP_UNREACHABLE();
}

constexpr bool is_integer(ValueClass cls) noexcept {
  switch (cls) {
  case ValueClass::I16:
  case ValueClass::I32:
  case ValueClass::I64: return true;
  case ValueClass::F32:
  case ValueClass::F64: return false;
  }
  PEPP_UNREACHABLE();
}

constexpr bool is_floating(ValueClass cls) noexcept { return !is_integer(cls); }

// Returns the text form of the class (e.g., i16, f64).
std::string to_string(ValueClass cls);
// Returns the class with the given text form, or nullopt if there is none.
std::optional<ValueClass> find_value_class(std::string_view name) noexcept;

// Returns the integer class occupying the given number of bytes, or nullopt if no class has that size.
std::optional<ValueClass> integer_class(u8 bytes) noexcept;
// Returns the integer class for a C integer type under the layout.
std::optional<ValueClass> integer_class(const c::DataLayout &layout, c::IntKind kind) noexcept;
// Returns the integer class for a pointer under the layout.
std::optional<ValueClass> pointer_class(const c::DataLayout &layout) noexcept;

} // namespace pepp::tc::ssa
