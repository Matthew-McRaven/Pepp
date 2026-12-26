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
#include <algorithm>
#include <array>

namespace pepp::tc {

TypeSpec DataLayout::int_spec(IntKind kind) const noexcept {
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

bits::Order byte_order_of(const DataLayout &layout) noexcept {
  return layout.byte_order == std::endian::big ? bits::Order::BigEndian : bits::Order::LittleEndian;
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

DataLayout pep10() noexcept {
  return DataLayout{
      .arch = Architecture::PEP10,
      .byte_order = std::endian::big,
      .char_is_signed = true,
      .has_atomics = false,
      .max_align = 2,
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

DataLayout rv32() noexcept {
  return DataLayout{
      .arch = Architecture::RISCV,
      .byte_order = std::endian::little,
      .char_is_signed = false,
      .has_atomics = true,
      .max_align = 8,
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

namespace {
// A target accepted by find_data_layout().
struct Target {
  std::string_view name;
  DataLayout (*layout)() noexcept;
};
constexpr std::string_view rv32_target = "rv32";
constexpr std::array targets{Target{"pep10", pep10}, Target{rv32_target, rv32}};
} // namespace

std::optional<DataLayout> find_data_layout(std::string_view name) noexcept {
  if (name.starts_with(rv32_target)) {
    if (name.substr(rv32_target.size()).starts_with('e')) return std::nullopt;
    name = rv32_target;
  }
  const auto it = std::ranges::find(targets, name, &Target::name);
  if (it == targets.end()) return std::nullopt;
  return it->layout();
}

std::string_view data_layout_name(const DataLayout &layout) noexcept {
  const auto it = std::ranges::find_if(targets, [&](const Target &target) {
    const DataLayout other = target.layout();
    return other.arch == layout.arch && other.ptr_t.size == layout.ptr_t.size;
  });
  if (it == targets.end()) return {};
  return it->name;
}

} // namespace pepp::tc
