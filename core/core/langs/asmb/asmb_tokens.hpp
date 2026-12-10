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
#include <string>
#include <type_traits>
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::lex {

enum class AsmbPunct : u16 {
  Comma,
  LParen,
  RParen,
};

// Subcategories of Custom tokens.
enum class AsmbCustom : u16 {
  SymbolDeclaration,
  MacroArgument,
  // A token standing in for expression text read from the lexer by the expression parser.
  Expression,
};

enum class Radix : u16 {
  Decimal,
  Hexadecimal,
};

// A token of assembly text. The text of a directive, symbol declaration, macro argument, comment, character, or string
// excludes its delimiters (e.g., the . of .BYTE).
struct AsmbToken : TokenHeader {
  constexpr bool is_punct(AsmbPunct p) const noexcept {
    return category == TokenCategory::Punct && subcategory<AsmbPunct>() == p;
  }
  constexpr bool is_custom(AsmbCustom kind) const noexcept {
    return category == TokenCategory::Custom && subcategory<AsmbCustom>() == kind;
  }
  constexpr Radix radix() const noexcept { return subcategory<Radix>(); }
  constexpr bool ends_line() const noexcept {
    return category == TokenCategory::Newline || category == TokenCategory::Eof;
  }
};

static_assert(std::is_trivially_destructible_v<AsmbToken>);

// Returns tok as Name(text), for errors about an unexpected token.
std::string token_repr(const AsmbToken &tok);

} // namespace pepp::tc::lex
