/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include <type_traits>
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::lex {

enum class MicroPunct : u16 {
  LBracket,
  RBracket,
  Eq,
  Comma,
  Semicolon,
};

enum class MicroCustom : u16 {
  // A line number (e.g., 12.), stored in value.
  LineNumber,
  UnitPre,
  UnitPost,
  SymbolDeclaration,
};

// A token of microcode. A symbol declaration omits its colon, and a comment keeps its //.
struct MicroToken : TokenHeader {
  constexpr bool is_punct(MicroPunct p) const noexcept {
    return category == TokenCategory::Punct && subcategory<MicroPunct>() == p;
  }
  constexpr bool is_custom(MicroCustom kind) const noexcept {
    return category == TokenCategory::Custom && subcategory<MicroCustom>() == kind;
  }
  constexpr Radix radix() const noexcept { return subcategory<Radix>(); }
};

static_assert(std::is_trivially_destructible_v<MicroToken>);

} // namespace pepp::tc::lex
