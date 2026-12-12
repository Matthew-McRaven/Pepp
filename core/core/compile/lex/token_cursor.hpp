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
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/lex/token_header.hpp"

namespace pepp::tc::lex {

template <typename Token>
concept CursorToken = std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>;

// A token producer whose tokens the cursor frees by calling release_tokens() once the cursor holds none of them.
template <typename Source, typename Token>
concept TokenSource = requires(Source &source) {
  { source.next_token() } -> std::same_as<Token *>;
  { source.release_tokens() } -> std::same_as<void>;
};

// A token stream with lookahead. Releasing every checkpoint frees the buffered tokens.
// A token stays valid until the buffer empties and a later peek() releases the source's tokens.
template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
class TokenCursor {
public:
  // An index into the cursor's buffer, for recovering a construct's tokens (e.g., a macro body).
  // Destroying the last Checkpoint invalidates it.
  struct TokenIndex {
    std::size_t value = 0;
  };

  // A savepoint that preserves the cursor's consumed tokens, so rollback() can rewind to it. commit() moves the
  // savepoint to the cursor's current position.
  class Checkpoint {
  public:
    explicit Checkpoint(TokenCursor &cursor);
    ~Checkpoint();
    Checkpoint(const Checkpoint &) = delete;
    Checkpoint &operator=(const Checkpoint &) = delete;
    Checkpoint(Checkpoint &&other) noexcept;
    Checkpoint &operator=(Checkpoint &&) = delete;

    void rollback() noexcept;
    void commit() noexcept;
    TokenIndex token_index() const noexcept;

  private:
    TokenCursor *_cursor;
    std::size_t _pos;
    support::Location _loc;
  };

  explicit TokenCursor(Lexer &lexer);

  const Token &peek();
  // Consume and return the next token. The reference is valid until a peek() follows an emptied buffer.
  const Token &advance();
  // Move the end location after a sub-parser (e.g., expr::parse) reads input directly.
  void advance_to(support::Location end) noexcept;
  // Returns the location just past the last token read.
  support::Location end_location() const noexcept;
  std::span<Token *const> matched_after(TokenIndex index) const noexcept;
  // Tokens consumed since the cursor last reclaimed them.
  std::span<Token *const> matched() const noexcept;
  // Tokens peeked but not yet consumed.
  std::span<Token *const> lookahead() const noexcept;
  // Append a token after any lookahead (e.g., one standing in for text that a sub-parser read). The token must stay
  // valid until the cursor consumes it.
  void push(Token *tok);
  std::size_t buffered_count() const noexcept;

private:
  void reclaim();
  void release_stale_tokens();

  Lexer &_lexer;
  // Defers freeing the source's tokens to the next peek(), so that advance() can return a reference.
  bool _tokens_stale = false;
  std::vector<Token *> _tokens;
  std::size_t _pos = 0;
  std::size_t _checkpoints = 0;
  support::Location _end_location;
};

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
TokenCursor<Lexer, Token>::Checkpoint::Checkpoint(TokenCursor &cursor)
    : _cursor(&cursor), _pos(cursor._pos), _loc(cursor._end_location) {
  ++_cursor->_checkpoints;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
TokenCursor<Lexer, Token>::Checkpoint::~Checkpoint() {
  if (_cursor) {
    --_cursor->_checkpoints;
    if (_cursor->_checkpoints == 0) _cursor->reclaim();
  }
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
TokenCursor<Lexer, Token>::Checkpoint::Checkpoint(Checkpoint &&other) noexcept
    : _cursor(std::exchange(other._cursor, nullptr)), _pos(other._pos), _loc(other._loc) {}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::Checkpoint::rollback() noexcept {
  _cursor->_pos = _pos;
  _cursor->_end_location = _loc;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::Checkpoint::commit() noexcept {
  _pos = _cursor->_pos;
  _loc = _cursor->_end_location;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
typename TokenCursor<Lexer, Token>::TokenIndex TokenCursor<Lexer, Token>::Checkpoint::token_index() const noexcept {
  return TokenIndex{_pos};
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
TokenCursor<Lexer, Token>::TokenCursor(Lexer &lexer) : _lexer(lexer) {}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::release_stale_tokens() {
  if (_tokens_stale && _tokens.empty()) {
    _lexer.release_tokens();
    _tokens_stale = false;
  }
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
const Token &TokenCursor<Lexer, Token>::peek() {
  release_stale_tokens();
  if (_pos == _tokens.size()) _tokens.push_back(_lexer.next_token());
  return *_tokens[_pos];
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
const Token &TokenCursor<Lexer, Token>::advance() {
  const Token &tok = peek();
  ++_pos;
  _end_location = tok.location.span.upper();
  if (_checkpoints == 0) reclaim();
  return tok;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::advance_to(support::Location end) noexcept {
  _end_location = end;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
support::Location TokenCursor<Lexer, Token>::end_location() const noexcept {
  return _end_location;
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenCursor<Lexer, Token>::matched_after(TokenIndex index) const noexcept {
  if (index.value >= _pos) return {};
  return std::span<Token *const>(_tokens).subspan(index.value, _pos - index.value);
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenCursor<Lexer, Token>::matched() const noexcept {
  return std::span<Token *const>(_tokens).first(_pos);
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenCursor<Lexer, Token>::lookahead() const noexcept {
  return std::span<Token *const>(_tokens).subspan(_pos);
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::push(Token *tok) {
  _tokens.push_back(tok);
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
std::size_t TokenCursor<Lexer, Token>::buffered_count() const noexcept {
  return _tokens.size();
}

template <typename Lexer, CursorToken Token>
  requires TokenSource<Lexer, Token>
void TokenCursor<Lexer, Token>::reclaim() {
  if (_pos == 0) return;
  if (_pos == _tokens.size()) {
    _tokens.clear();
    _pos = 0;
    _tokens_stale = true;
  } else {
    // Shift the unconsumed lookahead to the front. Keep the source's tokens, since the lookahead points into them.
    _tokens.erase(_tokens.begin(), _tokens.begin() + static_cast<std::ptrdiff_t>(_pos));
    _pos = 0;
  }
}

} // namespace pepp::tc::lex
