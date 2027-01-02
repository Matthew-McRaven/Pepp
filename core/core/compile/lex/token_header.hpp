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

#include <string>
#include <string_view>
#include <type_traits>
#include "core/compile/source/source_table.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::lex {

// Token kinds shared by all languages. A language category enum starts at FirstUser.
enum class TokenCategory : u8 {
  Invalid,
  Eof,
  Identifier,
  Punctuator,
  IntegerConstant,
  CharacterConstant,
  StringLiteral,
  Comment,
  Newline,
  ExpressionPlaceholder,
  FirstUser,
};

// Converts a language category enumerator to its TokenCategory value.
template <bits::ByteEnum Enum>
constexpr TokenCategory category_of(Enum category) noexcept {
  return static_cast<TokenCategory>(category);
}

// Token flags shared by all languages. Bits 2..7 are reserved for language-defined flags.
enum class TokenFlag : u8 {
  AtBol = 1u << 0,
  HasSpace = 1u << 1,
  FirstUser = 1u << 2,
};
consteval void is_bitflags(TokenFlag);

// The base class for arena-allocated tokens. A derived token must be trivially destructible (see BufferToken).
struct TokenHeader {
  TokenCategory category = TokenCategory::Invalid;
  u8 flags = 0;
  u16 subcategory_raw = 0;
  std::string_view text;
  support::SourceLocation location;
  u64 value = 0;

  template <bits::EnumFittingIn<u16> Enum>
  constexpr Enum subcategory() const noexcept {
    return static_cast<Enum>(subcategory_raw);
  }

  template <bits::EnumFittingIn<u16> Enum>
  constexpr void set_subcategory(Enum value) noexcept {
    subcategory_raw = static_cast<u16>(value);
  }

  // Returns true if this is punctuation of the given kind.
  template <bits::EnumFittingIn<u16> Enum>
  constexpr bool is_punct(Enum kind) const noexcept {
    return category == TokenCategory::Punctuator && subcategory<Enum>() == kind;
  }

  template <bits::ByteEnum Enum>
  constexpr bool is_category(Enum kind) const noexcept {
    return category == category_of(kind);
  }

  template <bits::ByteEnum Enum>
  constexpr bool has_flag(Enum mask) const noexcept {
    return (flags & static_cast<u8>(mask)) != 0;
  }
  template <bits::ByteEnum Enum>
  constexpr void set_flag(Enum mask, bool on = true) noexcept {
    if (on) flags |= static_cast<u8>(mask);
    else flags &= static_cast<u8>(~static_cast<u8>(mask));
  }

  constexpr bool is_eof() const noexcept { return category == TokenCategory::Eof; }
  constexpr bool at_bol() const noexcept { return has_flag(TokenFlag::AtBol); }
  constexpr bool has_space() const noexcept { return has_flag(TokenFlag::HasSpace); }
};

static_assert(std::is_trivially_destructible_v<TokenHeader>);

// Formats a token as Category(text). A language's overload formats its other categories and calls this for the rest.
std::string token_repr(const TokenHeader &tok);

template <typename Token>
concept BufferToken = std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>;

} // namespace pepp::tc::lex
