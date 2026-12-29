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

#include <array>
#include <map>
#include <utility>
#include <variant>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/types/bit_int.hpp"

namespace pepp::bts {
class ObjectArena;
}

namespace pepp::tc::c {

struct IntegerConstantValue;
enum class LiteralEncoding : u8;

enum class BuiltinKind : u8 {
  SChar = std::to_underlying(IntKind::SChar),
  UChar = std::to_underlying(IntKind::UChar),
  Short = std::to_underlying(IntKind::Short),
  UShort = std::to_underlying(IntKind::UShort),
  Int = std::to_underlying(IntKind::Int),
  UInt = std::to_underlying(IntKind::UInt),
  Long = std::to_underlying(IntKind::Long),
  ULong = std::to_underlying(IntKind::ULong),
  LLong = std::to_underlying(IntKind::LLong),
  ULLong = std::to_underlying(IntKind::ULLong),
  Void,
  Bool,
  Char,
  Float,
  Double,
  LongDouble,
  NullPtr,
};

enum class StandardIntRank : u8 { None, Bool, Char, Short, Int, Long, LongLong };

struct BuiltinType {
  BuiltinKind kind;
  // Zero size and alignment mark the absence of an object layout for void.
  PrimitiveSpec spec;
  StandardIntRank rank = StandardIntRank::None;
  bool is_signed_integer = false;
};

using IntegerConstantType = std::variant<const BuiltinType *, const BitIntType *>;

// The canonical built-in and bit-precise integer types for one compilation.
class BuiltinTypes {
public:
  BuiltinTypes(const DataLayout &layout, bts::ObjectArena &arena);
  BuiltinTypes(const BuiltinTypes &) = delete;
  BuiltinTypes &operator=(const BuiltinTypes &) = delete;

  const BuiltinType *get(BuiltinKind kind) const noexcept;
  const BuiltinType *get(IntKind kind) const noexcept;
  const BitIntType *get(BitIntType type);
  IntegerConstantType type_of(const IntegerConstantValue &constant);

  const BuiltinType *size_type() const noexcept;
  const BuiltinType *ptrdiff_type() const noexcept;
  const BuiltinType *intmax_type() const noexcept;
  const BuiltinType *uintmax_type() const noexcept;
  const BuiltinType *wchar_type() const noexcept;
  // The types char8_t, char16_t and char32_t (C23 7.30p3).
  const BuiltinType *char8_type() const noexcept;
  const BuiltinType *char16_type() const noexcept;
  const BuiltinType *char32_type() const noexcept;
  // Returns the type of a code unit of a string literal (C23 6.4.5p6) or of a prefixed character constant.
  const BuiltinType *code_unit_type(LiteralEncoding encoding) const noexcept;

private:
  std::array<BuiltinType, std::to_underlying(BuiltinKind::NullPtr) + 1> _builtins{};
  IntKind _size_type;
  IntKind _ptrdiff_type;
  IntKind _intmax_type;
  IntKind _uintmax_type;
  IntKind _wchar_type;
  IntKind _char16_type;
  IntKind _char32_type;
  bts::ObjectArena &_arena;
  std::map<std::pair<u16, bool>, const BitIntType *> _bit_ints;
};

} // namespace pepp::tc::c
