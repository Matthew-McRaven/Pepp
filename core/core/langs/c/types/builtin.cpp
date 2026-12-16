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

#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/c/lex/literal_int.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Returns the narrowest unsigned type of at least the given number of bytes, or ULLong if none is (C23 7.22.1.2).
IntKind least_unsigned(const DataLayout &layout, u8 bytes) {
  constexpr IntKind kinds[] = {IntKind::UChar, IntKind::UShort, IntKind::UInt, IntKind::ULong};
  for (const IntKind kind : kinds)
    if (layout.int_spec(kind).size >= bytes) return kind;
  return IntKind::ULLong;
}

} // namespace

BuiltinTypes::BuiltinTypes(const DataLayout &layout, bts::ObjectArena &arena)
    : _size_type(layout.size_type), _ptrdiff_type(layout.ptrdiff_type), _intmax_type(layout.intmax_type),
      _uintmax_type(layout.uintmax_type), _wchar_type(layout.wchar_type), _char16_type(least_unsigned(layout, 2)),
      _char32_type(least_unsigned(layout, 4)), _arena(arena) {
  using enum BuiltinKind;
  _builtins[std::to_underlying(Void)] = {Void, {0, 0}};
  _builtins[std::to_underlying(Bool)] = {Bool, layout.bool_t, StandardIntRank::Bool};
  _builtins[std::to_underlying(Char)] = {Char, layout.char_t, StandardIntRank::Char, layout.char_is_signed};
  _builtins[std::to_underlying(Float)] = {Float, layout.float_t};
  _builtins[std::to_underlying(Double)] = {Double, layout.double_t};
  _builtins[std::to_underlying(LongDouble)] = {LongDouble, layout.ldouble_t};
  // nullptr_t has the size and alignment of a pointer to char (C23 7.21.2p3).
  _builtins[std::to_underlying(NullPtr)] = {NullPtr, layout.ptr_t};

  constexpr std::pair<IntKind, StandardIntRank> ranks[] = {
      {IntKind::SChar, StandardIntRank::Char},     {IntKind::UChar, StandardIntRank::Char},
      {IntKind::Short, StandardIntRank::Short},    {IntKind::UShort, StandardIntRank::Short},
      {IntKind::Int, StandardIntRank::Int},        {IntKind::UInt, StandardIntRank::Int},
      {IntKind::Long, StandardIntRank::Long},      {IntKind::ULong, StandardIntRank::Long},
      {IntKind::LLong, StandardIntRank::LongLong}, {IntKind::ULLong, StandardIntRank::LongLong},
  };
  for (const auto &[kind, rank] : ranks) {
    const auto index = std::to_underlying(kind);
    _builtins[index] = {static_cast<BuiltinKind>(index), layout.int_spec(kind), rank, DataLayout::is_signed(kind)};
  }
}

const BuiltinType *BuiltinTypes::get(BuiltinKind kind) const noexcept { return &_builtins[std::to_underlying(kind)]; }

const BuiltinType *BuiltinTypes::get(IntKind kind) const noexcept { return &_builtins[std::to_underlying(kind)]; }

const BitIntType *BuiltinTypes::get(BitIntType type) {
  const auto key = std::pair{type.width, type.is_unsigned};
  const auto entry = _bit_ints.lower_bound(key);
  if (entry != _bit_ints.end() && entry->first == key) return entry->second;
  return _bit_ints.emplace_hint(entry, key, _arena.make<BitIntType>(type))->second;
}

IntegerLiteralType BuiltinTypes::type_of(const IntLiteral &literal) {
  if (const auto *kind = std::get_if<IntKind>(&literal.type)) return get(*kind);
  return get(std::get<BitIntType>(literal.type));
}

const BuiltinType *BuiltinTypes::size_type() const noexcept { return get(_size_type); }
const BuiltinType *BuiltinTypes::ptrdiff_type() const noexcept { return get(_ptrdiff_type); }
const BuiltinType *BuiltinTypes::intmax_type() const noexcept { return get(_intmax_type); }
const BuiltinType *BuiltinTypes::uintmax_type() const noexcept { return get(_uintmax_type); }
const BuiltinType *BuiltinTypes::wchar_type() const noexcept { return get(_wchar_type); }
const BuiltinType *BuiltinTypes::char8_type() const noexcept { return get(IntKind::UChar); }
const BuiltinType *BuiltinTypes::char16_type() const noexcept { return get(_char16_type); }
const BuiltinType *BuiltinTypes::char32_type() const noexcept { return get(_char32_type); }

const BuiltinType *BuiltinTypes::code_unit_type(LiteralEncoding encoding) const noexcept {
  switch (encoding) {
  case LiteralEncoding::None: return get(BuiltinKind::Char);
  case LiteralEncoding::Utf8: return char8_type();
  case LiteralEncoding::Utf16: return char16_type();
  case LiteralEncoding::Utf32: return char32_type();
  case LiteralEncoding::Wide: return wchar_type();
  }
  PEPP_UNREACHABLE();
}

} // namespace pepp::tc::c
