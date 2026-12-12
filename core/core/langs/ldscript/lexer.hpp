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
#include <vector>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/token_header.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/expr/ir.hpp"

namespace pepp::tc::ldscript {

enum class Punct : u16 {
  LBrace,
  RBrace,
  LParen,
  RParen,
  Semi,
  Colon,
  Comma,
  Eq,
  PlusEq,
  MinusEq,
  StarEq,
  SlashEq,
  AmpEq,
  PipeEq,
  ShlEq,
  ShrEq,
};

// A token kind specific to linker scripts.
enum class Category : u8 {
  // A token standing in for expression text read by the expression parser.
  ExpressionPlaceholder = static_cast<u8>(lex::TokenCategory::FirstUser),
};

enum class CommentKind : u16 {
  Line,
  Block,
};

// A linker-script token extending TokenHeader with typed accessors for Punct and CommentKind.
struct Token : lex::TokenHeader {
  constexpr Punct punct() const noexcept { return subcategory<Punct>(); }
  constexpr bool is_assignment() const noexcept {
    return category == lex::TokenCategory::Punct && subcategory<Punct>() >= Punct::Eq;
  }
  constexpr CommentKind comment_kind() const noexcept { return subcategory<CommentKind>(); }
  constexpr bool is_name() const noexcept {
    return category == lex::TokenCategory::Ident || category == lex::TokenCategory::String;
  }
};

static_assert(std::is_trivially_destructible_v<Token>);

// punction/operators converted to pretty strings.
std::string_view to_string(Punct p) noexcept;
// Formats tok as Category(text) for diagnostics and tests.
std::string token_repr(const Token &tok);
// Returns true if text lexes as a single unquoted name.
bool is_unquoted_identifier(std::string_view text);

// Lexer for GNU-compatible linker scripts. Arithmetic expressions are delegated to the expr sub-parser.
class Lexer : public lex::LexerBase {
public:
  using lex::LexerBase::LexerBase;
  // Returns the next token, valid until release_tokens() frees it.
  Token *next_token();
  // Resume lexing where a sub-parser stopped, and return a placeholder for the text it consumed, valid until
  // release_tokens() frees it. The placeholder stores the expression the sub-parser read.
  Token *resume_after(support::SeekableData after, support::Location start, expr::Tree tree);
  // Returns the expression stored for a placeholder from resume_after().
  const expr::Tree &expression(const Token &placeholder) const;
  // Frees every token returned so far, and the expressions stored for them. The cursor calls this once it holds none
  // of them.
  void release_tokens() noexcept;

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  Token read_token();
  Token make_token(lex::TokenCategory category, support::Location start, std::string_view text) const noexcept;
  Token make_comment(CommentKind kind, support::Location start, std::string_view text) const noexcept;
  Token make_punct(Punct kind, support::Location start, std::string_view text) const noexcept;

  bts::ObjectArena _arena;
  // Indexed by Token::value of an ExpressionPlaceholder.
  std::vector<expr::Tree> _expressions;
};

} // namespace pepp::tc::ldscript
