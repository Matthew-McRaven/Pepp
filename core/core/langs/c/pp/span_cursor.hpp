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
#include <string_view>
#include "core/compile/source/location.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {

// A read position in the tokens of one line. Past the last token, it reads Eof.
class SpanCursor {
public:
  // Errors past the last token are reported at the location where the line ends.
  SpanCursor(std::span<Token> tokens, support::SourceLocation line_end) : _tokens(tokens), _end(line_end) {}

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
  std::span<Token> rest() const { return _tokens.subspan(_pos); }
  // Returns every token of the line, including those already read.
  std::span<Token> line() const { return _tokens; }

private:
  std::span<Token> _tokens;
  std::size_t _pos = 0;
  support::SourceLocation _end;
};

// Each match consumes and returns the next token if it has the given kind, otherwise returns null and consumes nothing.
inline const Token *match(SpanCursor &cursor, Punct punct) {
  return cursor.peek().is_punct(punct) ? &cursor.advance() : nullptr;
}
inline const Token *match(SpanCursor &cursor, lex::TokenCategory category) {
  return cursor.peek().category == category ? &cursor.advance() : nullptr;
}
inline const Token *match_ident(SpanCursor &cursor, std::string_view spelling) {
  const Token &tok = cursor.peek();
  return tok.category == lex::TokenCategory::Ident && tok.text == spelling ? &cursor.advance() : nullptr;
}

} // namespace pepp::tc::c
