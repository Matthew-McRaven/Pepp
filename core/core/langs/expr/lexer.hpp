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
#include <optional>
#include <string>
#include <type_traits>
#include "core/compile/lex/lexer_base.hpp"
#include "core/compile/lex/token_header.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/expr/ir.hpp"
#include "core/langs/expr/options.hpp"

namespace pepp::tc::expr {

enum class Punct : u16 {
  LParen,
  RParen,
  Comma,
  Dot,
  BitNot,
  Bang,
  BangEq,
  LAngle,
  LAngleEq,
  LAngle2,
  RAngle,
  RAngleEq,
  RAngle2,
  Eq2,
  Plus,
  Minus,
  Star,
  Slash,
  Percent,
  Amp,
  Amp2,
  Pipe,
  Pipe2,
  Caret,
};

// An expression token. Integer tokens carry the radix they were written in.
struct Token : lex::TokenHeader {
  constexpr Punct punct() const noexcept { return subcategory<Punct>(); }
  constexpr bits::Radix radix() const noexcept { return subcategory<bits::Radix>(); }
};

static_assert(std::is_trivially_destructible_v<Token>);

// std::nullopt if p is not an operator of that arity.
std::optional<UnaryOp> unary_op(Punct p) noexcept;
std::optional<BinaryOp> binary_op(Punct p) noexcept;

// Returns tok as Name(text), the form the lexer tests compare.
std::string token_repr(const Token &tok);

class ExpressionLexer : public lex::LexerBase {
public:
  explicit ExpressionLexer(support::SeekableData &&data, Options options = {});
  // Returns the next token, valid until release_tokens() frees it.
  Token *next_token();
  // Frees every token returned so far. The cursor calls this once it holds none of them.
  void release_tokens() noexcept;

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  Token read_token();
  // Skip whitespace and closed block comments.
  void skip_blanks();
  // Create tokens that span from start to _cursor.
  Token make_token(lex::TokenCategory category, support::Location start, std::string_view text) const noexcept;
  Token integer(support::Location start) const noexcept;
  Token name(support::Location start) const noexcept;
  Token make_punct(Punct kind, support::Location start) const noexcept;

  Options _options;
  bts::ObjectArena _arena;
};

} // namespace pepp::tc::expr
