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

#include <string_view>
#include <type_traits>
#include "core/compile/source/source_table.hpp"
#include "core/integers.h"

namespace pepp::tc::lex {

enum class TokenCategory : u8 {
  Invalid,
  Eof,
  Ident,
  Keyword,
  Punct,
  Int,
  Float,
  PPNum,
  Char,
  String,
  Comment,
  Directive,
  Marker,
  Newline,
  Custom,
};

// The subcategory of an Int token, for languages with only decimal and hexadecimal integers.
enum class Radix : u16 {
  Decimal,
  Hexadecimal,
};

// Shared token flag bits. Bits 2..7 are free for language-specific flags.
namespace token_flag {
inline constexpr u8 AtBol = 1u << 0;
inline constexpr u8 HasSpace = 1u << 1;
inline constexpr u8 FirstUser = 1u << 2;
} // namespace token_flag

// The shared, plain-old-data baseline for arena-allocated tokens.
// Do not store anything in here which needs to be destructed.
struct TokenHeader {
  TokenCategory category = TokenCategory::Invalid;
  u8 flags = 0;
  u16 subcategory_raw = 0;
  std::string_view text;
  support::SourceLocation location;
  u64 value = 0;

  template <typename Enum>
    requires std::is_enum_v<Enum> && (sizeof(Enum) <= sizeof(u16))
  constexpr Enum subcategory() const noexcept {
    return static_cast<Enum>(subcategory_raw);
  }

  template <typename Enum>
    requires std::is_enum_v<Enum> && (sizeof(Enum) <= sizeof(u16))
  constexpr void set_subcategory(Enum value) noexcept {
    subcategory_raw = static_cast<u16>(value);
  }

  constexpr bool has_flag(u8 mask) const noexcept { return (flags & mask) != 0; }
  constexpr void set_flag(u8 mask, bool on = true) noexcept {
    if (on) flags |= mask;
    else flags &= static_cast<u8>(~mask);
  }

  constexpr bool at_bol() const noexcept { return has_flag(token_flag::AtBol); }
  constexpr bool has_space() const noexcept { return has_flag(token_flag::HasSpace); }
};

static_assert(std::is_trivially_destructible_v<TokenHeader>);

} // namespace pepp::tc::lex
