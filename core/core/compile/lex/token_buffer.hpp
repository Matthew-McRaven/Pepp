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

#include <concepts>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <vector>
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::lex {

template <typename Source, typename Token>
concept TokenSource = requires(Source &source) {
  { source.next_token() } -> std::same_as<Token *>;
  { source.release_tokens() } -> std::same_as<void>;
};

// A token stream with lookahead. A token stays valid until release() empties the buffer and the next peek() frees it.
template <BufferToken Token, TokenSource<Token> Lexer>
class TokenBuffer {
public:
  class Mark;

  // An index into the buffer, for recovering a construct's tokens (e.g., a macro body).
  // Valid until the next release().
  class TokenIndex {
    friend class TokenBuffer;
    friend class Mark;
    explicit TokenIndex(std::size_t value) : _value(value) {}
    std::size_t _value;
  };

  explicit TokenBuffer(Lexer &lexer);
  TokenBuffer(const TokenBuffer &) = delete;
  TokenBuffer &operator=(const TokenBuffer &) = delete;

  // Offset 0 is the next token.
  const Token &peek(std::size_t ahead = 0);
  // Consume and return the next token, valid until the peek() after an emptying release().
  const Token &advance();
  // Returns the location just past the last token read.
  support::Location end_location() const noexcept;
  std::span<Token *const> matched_after(TokenIndex index) const noexcept;
  // Tokens consumed since the last release().
  std::span<Token *const> matched() const noexcept;
  // Tokens peeked but not yet consumed.
  std::span<Token *const> lookahead() const noexcept;
  // Append a token after any lookahead, standing in for text read by a sub-parser (e.g., expr::parse). The token must
  // stay valid until the buffer consumes it.
  void push(Token *tok);
  // Allocate the tokens after peek(), which can free earlier ones. The span must not alias lookahead() or matched().
  void replace_next(std::span<Token *const> tokens);
  // Drop the consumed tokens, and keep any lookahead.
  void release();

private:
  bool has_marks() const noexcept { return _marks != 0; }
  void release_stale_tokens();

  Lexer &_lexer;
  // True while the source's tokens await freeing at the next peek(), so that advance() can return a reference.
  bool _tokens_stale = false;
  std::vector<Token *> _tokens;
  std::size_t _pos = 0;
  std::size_t _marks = 0;
  support::Location _end_location;
};

// A scope keeping consumed tokens buffered. The outermost Mark releases them when it ends.
template <BufferToken Token, TokenSource<Token> Lexer> class TokenBuffer<Token, Lexer>::Mark {
public:
  explicit Mark(TokenBuffer &buffer) : _buffer(buffer), _start(buffer._pos) { ++buffer._marks; }
  ~Mark() {
    if (--_buffer._marks == 0) _buffer.release();
  }
  Mark(const Mark &) = delete;
  Mark &operator=(const Mark &) = delete;

  TokenIndex token_index() const noexcept { return TokenIndex(_start); }

private:
  TokenBuffer &_buffer;
  std::size_t _start;
};

template <BufferToken Token, TokenSource<Token> Lexer>
TokenBuffer<Token, Lexer>::TokenBuffer(Lexer &lexer) : _lexer(lexer) {}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::release_stale_tokens() {
  if (_tokens_stale && _tokens.empty()) {
    _lexer.release_tokens();
    _tokens_stale = false;
  }
}

template <BufferToken Token, TokenSource<Token> Lexer> const Token &TokenBuffer<Token, Lexer>::peek(std::size_t ahead) {
  release_stale_tokens();
  while (_tokens.size() - _pos <= ahead) _tokens.push_back(_lexer.next_token());
  return *_tokens[_pos + ahead];
}

template <BufferToken Token, TokenSource<Token> Lexer>
const Token &TokenBuffer<Token, Lexer>::advance() {
  const Token &tok = peek();
  ++_pos;
  _end_location = tok.location.span.upper();
  return tok;
}

template <BufferToken Token, TokenSource<Token> Lexer>
support::Location TokenBuffer<Token, Lexer>::end_location() const noexcept {
  return _end_location;
}

template <BufferToken Token, TokenSource<Token> Lexer>
std::span<Token *const> TokenBuffer<Token, Lexer>::matched_after(TokenIndex index) const noexcept {
  if (index._value >= _pos) return {};
  return std::span<Token *const>(_tokens).subspan(index._value, _pos - index._value);
}

template <BufferToken Token, TokenSource<Token> Lexer>
std::span<Token *const> TokenBuffer<Token, Lexer>::matched() const noexcept {
  return std::span<Token *const>(_tokens).first(_pos);
}

template <BufferToken Token, TokenSource<Token> Lexer>
std::span<Token *const> TokenBuffer<Token, Lexer>::lookahead() const noexcept {
  return std::span<Token *const>(_tokens).subspan(_pos);
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::push(Token *tok) {
  _tokens.push_back(tok);
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::replace_next(std::span<Token *const> tokens) {
  if (_pos == _tokens.size()) throw std::logic_error("replace_next: no token is buffered ahead");
  const auto at = _tokens.begin() + static_cast<std::ptrdiff_t>(_pos);
  _tokens.insert(_tokens.erase(at), tokens.begin(), tokens.end());
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::release() {
  if (has_marks()) throw std::logic_error("Cannot release tokens with an open mark");
  if (_pos == 0) return;
  if (_pos == _tokens.size()) {
    _tokens.clear();
    _pos = 0;
    _tokens_stale = true;
  } else {
    // Keep the source's tokens, since the lookahead points into them.
    _tokens.erase(_tokens.begin(), _tokens.begin() + static_cast<std::ptrdiff_t>(_pos));
    _pos = 0;
  }
}

// Consume and return the next token if it has the given category or punctuator, otherwise return null.
template <BufferToken Token, TokenSource<Token> Lexer, bits::ByteEnum Enum>
const Token *match(TokenBuffer<Token, Lexer> &buffer, Enum category) {
  return buffer.peek().is_category(category) ? &buffer.advance() : nullptr;
}
template <BufferToken Token, TokenSource<Token> Lexer, bits::EnumFittingIn<u16> Enum>
const Token *match_punct(TokenBuffer<Token, Lexer> &buffer, Enum punct) {
  return buffer.peek().is_punct(punct) ? &buffer.advance() : nullptr;
}

} // namespace pepp::tc::lex
