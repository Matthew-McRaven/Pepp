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
#include "core/math/bitmanip/radix.hpp"

namespace pepp::tc::asmb {

// The kinds of token specific to assembly text.
enum class Category : u8 {
  Directive = static_cast<u8>(lex::TokenCategory::FirstUser),
  SymbolDeclaration,
  MacroArgument,
  // Written by the preprocessor (e.g., # 7 "a.c" 1). Its text is the escaped file name, and its value the line.
  LineMarker,
};

// A token of assembly text. The text of a directive, symbol declaration, macro argument, comment, character, or string
// excludes its delimiters (e.g., the . of .BYTE).
struct Token : lex::TokenHeader {
  constexpr bits::Radix radix() const noexcept { return subcategory<bits::Radix>(); }
  constexpr bool ends_line() const noexcept {
    return category == lex::TokenCategory::Newline || category == lex::TokenCategory::Eof;
  }
};

static_assert(std::is_trivially_destructible_v<Token>);

// Returns tok as Name(text), for errors about an unexpected token.
std::string token_repr(const Token &tok);

} // namespace pepp::tc::asmb
