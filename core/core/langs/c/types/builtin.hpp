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
#include <utility>
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::c {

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
};

enum class StandardIntRank : u8 { None, Bool, Char, Short, Int, Long, LongLong };

struct BuiltinType {
  BuiltinKind kind;
  // Zero size and alignment mark the absence of an object layout for void.
  TypeSpec spec;
  StandardIntRank rank = StandardIntRank::None;
  bool is_signed_integer = false;
};

// The canonical built-in types for one compilation.
class BuiltinTypes {
public:
  explicit BuiltinTypes(const DataLayout &layout) noexcept;
  BuiltinTypes(const BuiltinTypes &) = delete;
  BuiltinTypes &operator=(const BuiltinTypes &) = delete;

  const BuiltinType *get(BuiltinKind kind) const noexcept;
  const BuiltinType *get(IntKind kind) const noexcept;

  const BuiltinType *size_type() const noexcept;
  const BuiltinType *ptrdiff_type() const noexcept;
  const BuiltinType *intmax_type() const noexcept;
  const BuiltinType *uintmax_type() const noexcept;
  const BuiltinType *wchar_type() const noexcept;

private:
  std::array<BuiltinType, std::to_underlying(BuiltinKind::LongDouble) + 1> _builtins{};
  IntKind _size_type;
  IntKind _ptrdiff_type;
  IntKind _intmax_type;
  IntKind _uintmax_type;
  IntKind _wchar_type;
};

} // namespace pepp::tc::c
