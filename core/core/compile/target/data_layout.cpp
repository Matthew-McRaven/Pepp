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

#include "core/compile/target/data_layout.hpp"
#include <utility>
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc {

PrimitiveSpec DataLayout::int_spec(IntKind kind) const noexcept {
  switch (kind) {
  case IntKind::SChar:
  case IntKind::UChar: return char_t;
  case IntKind::Short:
  case IntKind::UShort: return short_t;
  case IntKind::Int:
  case IntKind::UInt: return int_t;
  case IntKind::Long:
  case IntKind::ULong: return long_t;
  case IntKind::LLong:
  case IntKind::ULLong: return llong_t;
  }
  return int_t;
}

bool DataLayout::is_signed(IntKind kind) noexcept {
  switch (kind) {
  case IntKind::SChar:
  case IntKind::Short:
  case IntKind::Int:
  case IntKind::Long:
  case IntKind::LLong: return true;
  case IntKind::UChar:
  case IntKind::UShort:
  case IntKind::UInt:
  case IntKind::ULong:
  case IntKind::ULLong: return false;
  }
  return false;
}

IntKind DataLayout::to_unsigned(IntKind kind) noexcept { return static_cast<IntKind>(std::to_underlying(kind) | 1); }

u64 DataLayout::max_value(IntKind kind) const noexcept {
  const u8 bytes = int_spec(kind).size;
  return is_signed(kind) ? bits::max_signed(bytes) : bits::mask(bytes);
}

IntKind DataLayout::exact_width_type(u8 bytes) const noexcept {
  constexpr IntKind kinds[] = {IntKind::SChar, IntKind::Short, IntKind::Long, IntKind::Int};
  for (const IntKind kind : kinds)
    if (int_spec(kind).size == bytes) return kind;
  return IntKind::LLong;
}

IntKind DataLayout::fastest_type(u8 bytes) const noexcept {
  return int_t.size >= bytes ? IntKind::Int : exact_width_type(bytes);
}

namespace {
constexpr std::string_view pep10_target = "pep10";
constexpr std::string_view rv32_target = "rv32";
} // namespace

DataLayout pep10_data_layout() noexcept {
  return DataLayout{
      .name = pep10_target,
      .arch = Architecture::PEP10,
      .byte_order = bits::Order::BigEndian,
      .char_is_signed = true,
      .has_atomics = false,
      .max_align = 2,
      // The largest power of two in a 16-bit address space.
      .max_extended_align = 0x8000,
      .bool_t = {1, 1},
      .char_t = {1, 1},
      .short_t = {2, 2},
      .int_t = {2, 2},
      .long_t = {4, 2},
      .llong_t = {8, 2},
      .float_t = {4, 2},
      .double_t = {8, 2},
      .ldouble_t = {8, 2},
      .ptr_t = {2, 2},
      .size_type = IntKind::UInt,
      .ptrdiff_type = IntKind::Int,
      .intmax_type = IntKind::LLong,
      .uintmax_type = IntKind::ULLong,
      .wchar_type = IntKind::Long,
  };
}

DataLayout rv32_data_layout() noexcept {
  return DataLayout{
      .name = rv32_target,
      .arch = Architecture::RISCV,
      .byte_order = bits::Order::LittleEndian,
      .char_is_signed = false,
      .has_atomics = true,
      .max_align = 8,
      // GCC's maximum for ELF targets.
      .max_extended_align = 1u << 28,
      .bool_t = {1, 1},
      .char_t = {1, 1},
      .short_t = {2, 2},
      .int_t = {4, 4},
      .long_t = {4, 4},
      .llong_t = {8, 8},
      .float_t = {4, 4},
      .double_t = {8, 8},
      .ldouble_t = {8, 8},
      .ptr_t = {4, 4},
      .size_type = IntKind::UInt,
      .ptrdiff_type = IntKind::Int,
      .intmax_type = IntKind::LLong,
      .uintmax_type = IntKind::ULLong,
      .wchar_type = IntKind::Int,
  };
}

std::optional<DataLayout> find_data_layout(std::string_view name) noexcept {
  if (name == pep10_target) return pep10_data_layout();
  else if (name.starts_with(rv32_target) && !name.substr(rv32_target.size()).starts_with('e'))
    return rv32_data_layout();
  return std::nullopt;
}

std::string_view data_layout_name(const DataLayout &layout) noexcept { return layout.name; }

} // namespace pepp::tc
