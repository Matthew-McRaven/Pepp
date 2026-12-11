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

// The kinds of token specific to assembly text.
enum class AsmbCategory : u8 {
  Directive = static_cast<u8>(TokenCategory::FirstUser),
  SymbolDeclaration,
  MacroArgument,
  // A token standing in for expression text read from the lexer by the expression parser.
  Expression,
};

// A token of assembly text. The text of a directive, symbol declaration, macro argument, comment, character, or string
// excludes its delimiters (e.g., the . of .BYTE).
struct AsmbToken : TokenHeader {
  constexpr bool is_punct(AsmbPunct p) const noexcept {
    return category == TokenCategory::Punct && subcategory<AsmbPunct>() == p;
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
