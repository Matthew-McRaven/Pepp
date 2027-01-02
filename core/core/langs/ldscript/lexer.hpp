/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once
#include <string>
#include <string_view>
#include <type_traits>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/punct.hpp"
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::ldscript {

enum class CommentKind : u16 {
  Line,
  Block,
};

struct Token : lex::TokenHeader {
  constexpr lex::Punct punct() const noexcept { return subcategory<lex::Punct>(); }
  constexpr bool is_assignment() const noexcept {
    return category == lex::TokenCategory::Punctuator && punct() >= lex::Punct::Eq && punct() <= lex::Punct::RAngle2Eq;
  }
  constexpr CommentKind comment_kind() const noexcept { return subcategory<CommentKind>(); }
  constexpr bool is_name() const noexcept {
    return category == lex::TokenCategory::Identifier || category == lex::TokenCategory::StringLiteral;
  }
};

static_assert(std::is_trivially_destructible_v<Token>);

// Formats tok as Category(text) for diagnostics and tests.
std::string token_repr(const Token &tok);
// Returns true if text lexes as a single unquoted name.
bool is_unquoted_identifier(std::string_view text);

// Lexer for GNU-compatible linker scripts. Arithmetic expressions are delegated to the expr sub-parser.
class Lexer : public lex::LexerWithArena<Token> {
public:
  using lex::LexerWithArena<Token>::LexerWithArena;
  // Returns the next token, valid until release_tokens() frees it.
  Token *next_token();

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  Token lex_token();
  Token make_comment(CommentKind kind, support::Location start, std::string_view text) const noexcept;
  Token make_punct(lex::Punct kind, support::Location start, std::string_view text) const noexcept;
};

} // namespace pepp::tc::ldscript
