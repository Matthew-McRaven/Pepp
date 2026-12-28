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

#include "core/compile/ir_tac/data_type.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/format.h"

namespace pepp::tc::tac {

namespace {
// Returns the encoding written as the letter, or nullopt for any other character.
std::optional<Encoding> find_encoding(char letter) noexcept {
  switch (letter) {
  case 'i': return Encoding::Bits;
  case 's': return Encoding::Signed;
  case 'u': return Encoding::Unsigned;
  case 'f': return Encoding::Float;
  default: return std::nullopt;
  }
}
} // namespace

std::string to_string(DataType type) {
  switch (type.encoding) {
  case Encoding::Bits: return fmt::format("i{}", type.bits);
  case Encoding::Signed: return fmt::format("s{}", type.bits);
  case Encoding::Unsigned: return fmt::format("u{}", type.bits);
  case Encoding::Float: return fmt::format("f{}", type.bits);
  }
  return {};
}

bool is_valid(DataType type) noexcept {
  using namespace bits;
  return value_class(type) ||
         (type.bits == 8 && any(type.encoding & (Encoding::Bits | Encoding::Signed | Encoding::Unsigned)));
}

std::optional<DataType> find_data_type(std::string_view text) noexcept {
  if (text.empty()) return std::nullopt;
  const auto encoding = find_encoding(text.front());
  const auto width = bits::from_chars_exact<u8>(text.substr(1));
  if (!encoding || !width) return std::nullopt;
  const DataType ret{.encoding = *encoding, .bits = *width};
  return is_valid(ret) ? std::optional{ret} : std::nullopt;
}

std::optional<ValueClass> value_class(DataType type) noexcept {
  switch (type.encoding) {
  case Encoding::Bits:
  case Encoding::Signed:
  case Encoding::Unsigned: return type.bits % 8 == 0 ? integer_class(type.bits / 8) : std::nullopt;
  case Encoding::Float:
    if (type.bits == 8 * size_of(ValueClass::F32)) return ValueClass::F32;
    else if (type.bits == 8 * size_of(ValueClass::F64)) return ValueClass::F64;
    return std::nullopt;
  }
  return std::nullopt;
}

DataType data_type_of(ValueClass cls) noexcept {
  return {is_integer(cls) ? Encoding::Bits : Encoding::Float, static_cast<u8>(8 * size_of(cls))};
}

DataType pointer_type(const DataLayout &layout) { return data_type_of(pointer_class(layout).value()); }

std::optional<ValueClass> promoted_class(DataType type, const DataLayout &layout) noexcept {
  if (type.bits == 0) return std::nullopt;
  const auto int_class = integer_class(layout, IntKind::Int);
  if (type.encoding != Encoding::Float && int_class && type.bits < 8 * size_of(*int_class)) return int_class;
  return value_class(type);
}

u32 promoted_size(DataType type, const DataLayout &layout) { return size_of(promoted_class(type, layout).value()); }

} // namespace pepp::tc::tac
