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

#include "core/compile/ir_ssa/value_class.hpp"
#include <array>
#include <utility>
#include "fmt/format.h"

namespace pepp::tc::ssa {

namespace {
constexpr std::array classes{ValueClass::I16, ValueClass::I32, ValueClass::I64, ValueClass::F32, ValueClass::F64};
static_assert(classes.size() == std::to_underlying(ValueClass::F64));
} // namespace

std::string to_string(ValueClass cls) {
  if (cls == ValueClass::None) return "()";
  else return fmt::format("{}{}", is_integer(cls) ? 'i' : 'f', 8 * size_of(cls));
}

std::optional<ValueClass> find_value_class(std::string_view name) noexcept {
  for (const ValueClass cls : classes)
    if (to_string(cls) == name) return cls;
  return std::nullopt;
}

std::optional<ValueClass> integer_class(u8 bytes) noexcept {
  switch (bytes) {
  case size_of(ValueClass::I16): return ValueClass::I16;
  case size_of(ValueClass::I32): return ValueClass::I32;
  case size_of(ValueClass::I64): return ValueClass::I64;
  default: return std::nullopt;
  }
}

std::optional<ValueClass> integer_class(const c::DataLayout &layout, c::IntKind kind) noexcept {
  return integer_class(layout.int_spec(kind).size);
}

std::optional<ValueClass> pointer_class(const c::DataLayout &layout) noexcept {
  return integer_class(layout.ptr_t.size);
}

} // namespace pepp::tc::ssa
