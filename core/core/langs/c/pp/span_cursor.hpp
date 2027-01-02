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

#include <algorithm>
#include <cstddef>
#include <span>
#include "core/compile/source/source_table.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

// Returns the Eof token ending a token list.
inline const Token &eof_token() {
  static const Token eof = [] {
    Token tok;
    tok.category = lex::TokenCategory::Eof;
    tok.set_flag(lex::TokenFlag::AtBol);
    return tok;
  }();
  return eof;
}

// Returns the token at an index, or Eof past the end of the tokens.
inline const Token &token_at(std::span<const Token> tokens, std::size_t i) {
  return i < tokens.size() ? tokens[i] : eof_token();
}

// A read position in the tokens of one line. Past the last token, it reads Eof.
template <typename T> class BasicSpanCursor {
public:
  // Use the supplied location for diagnostics past the last token.
  BasicSpanCursor(std::span<T> tokens, support::SourceLocation line_end) : _tokens(tokens), _end(line_end) {}

  const Token &peek() const { return token_at(_tokens, _pos); }
  // Returns the next token and moves past it, or returns Eof at the end.
  const Token &advance() {
    const Token &tok = peek();
    if (!at_end()) ++_pos;
    return tok;
  }
  bool at_end() const { return _pos >= _tokens.size(); }
  void skip(std::size_t count) { _pos = std::min(_pos + count, _tokens.size()); }
  // Returns the location of the next token, or where the line ends.
  support::SourceLocation location() const { return at_end() ? _end : _tokens[_pos].location; }
  // Returns the tokens not yet read.
  std::span<T> rest() const { return _tokens.subspan(_pos); }
  // Returns every token of the line, including those already read.
  std::span<T> line() const { return _tokens; }

private:
  std::span<T> _tokens;
  std::size_t _pos = 0;
  support::SourceLocation _end;
};

using SpanCursor = BasicSpanCursor<Token>;
using ConstSpanCursor = BasicSpanCursor<const Token>;

// Consume and return the next token if its kind matches. Otherwise, return null without advancing.
template <typename T> const Token *match(BasicSpanCursor<T> &cursor, Punct punct) {
  return cursor.peek().is_punct(punct) ? &cursor.advance() : nullptr;
}
template <typename T> const Token *match(BasicSpanCursor<T> &cursor, lex::TokenCategory category) {
  return cursor.peek().category == category ? &cursor.advance() : nullptr;
}
template <typename T> const Token *match_ident(BasicSpanCursor<T> &cursor, PPIdent ident) {
  return cursor.peek().is_ident(ident) ? &cursor.advance() : nullptr;
}

} // namespace pepp::tc::c
