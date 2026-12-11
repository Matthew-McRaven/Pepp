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

#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/lex/token_header.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::lex {

// A non-virtual lookahead cursor over POD tokens. Between checkpoints, it reclaims consumed entries and arena memory.
template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
class TokenCursor {
public:
  // An index into the cursor's buffer, for recovering a construct's tokens (e.g., a macro body).
  // Invalid once the last Checkpoint is destroyed, so do not keep it past the scope where it was created.
  struct TokenIndex {
    std::size_t value = 0;
  };

  // A savepoint. While one exists, the cursor keeps consumed tokens so rollback() can rewind to it. commit() moves it to
  // the current position.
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
    std::size_t _saved_pos;
    support::Location _saved_upper;
  };

  explicit TokenCursor(Lexer &lexer, bts::ObjectArena *arena = nullptr);

  const Token &peek();
  Token advance();
  // Advance the recorded end location after a sub-parser (e.g., expr::parse) consumes input directly.
  void advance_to(support::Location upper) noexcept;
  support::Location last_upper() const noexcept;
  std::span<const Token> matched_after(TokenIndex index) const noexcept;
  // Tokens consumed since the cursor last reclaimed them.
  std::span<const Token> matched() const noexcept;
  // Tokens peeked but not yet consumed.
  std::span<const Token> lookahead() const noexcept;
  // Append tok after any lookahead (e.g., a token standing in for text read from the lexer by a sub-parser).
  void push(const Token &tok);
  std::size_t buffered_count() const noexcept;

private:
  void reclaim();

  Lexer &_lexer;
  bts::ObjectArena *_arena = nullptr;
  std::vector<Token> _tokens;
  std::size_t _pos = 0;
  std::size_t _checkpoints = 0;
  support::Location _last_upper;
};

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
TokenCursor<Lexer, Token>::Checkpoint::Checkpoint(TokenCursor &cursor)
    : _cursor(&cursor), _saved_pos(cursor._pos), _saved_upper(cursor._last_upper) {
  ++_cursor->_checkpoints;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
TokenCursor<Lexer, Token>::Checkpoint::~Checkpoint() {
  if (_cursor) {
    --_cursor->_checkpoints;
    if (_cursor->_checkpoints == 0) _cursor->reclaim();
  }
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
TokenCursor<Lexer, Token>::Checkpoint::Checkpoint(Checkpoint &&other) noexcept
    : _cursor(std::exchange(other._cursor, nullptr)), _saved_pos(other._saved_pos), _saved_upper(other._saved_upper) {}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
void TokenCursor<Lexer, Token>::Checkpoint::rollback() noexcept {
  _cursor->_pos = _saved_pos;
  _cursor->_last_upper = _saved_upper;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
void TokenCursor<Lexer, Token>::Checkpoint::commit() noexcept {
  _saved_pos = _cursor->_pos;
  _saved_upper = _cursor->_last_upper;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
typename TokenCursor<Lexer, Token>::TokenIndex TokenCursor<Lexer, Token>::Checkpoint::token_index() const noexcept {
  return TokenIndex{_saved_pos};
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
TokenCursor<Lexer, Token>::TokenCursor(Lexer &lexer, bts::ObjectArena *arena) : _lexer(lexer), _arena(arena) {}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
const Token &TokenCursor<Lexer, Token>::peek() {
  if (_pos == _tokens.size()) _tokens.push_back(_lexer.next_token());
  return _tokens[_pos];
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
Token TokenCursor<Lexer, Token>::advance() {
  Token tok = peek();
  ++_pos;
  _last_upper = tok.location.span.upper();
  if (_checkpoints == 0) reclaim();
  return tok;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
void TokenCursor<Lexer, Token>::advance_to(support::Location upper) noexcept {
  _last_upper = upper;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
support::Location TokenCursor<Lexer, Token>::last_upper() const noexcept {
  return _last_upper;
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
std::span<const Token> TokenCursor<Lexer, Token>::matched_after(TokenIndex index) const noexcept {
  if (index.value >= _pos) return {};
  return std::span<const Token>(_tokens).subspan(index.value, _pos - index.value);
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
std::span<const Token> TokenCursor<Lexer, Token>::matched() const noexcept {
  return std::span<const Token>(_tokens).first(_pos);
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
std::span<const Token> TokenCursor<Lexer, Token>::lookahead() const noexcept {
  return std::span<const Token>(_tokens).subspan(_pos);
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
void TokenCursor<Lexer, Token>::push(const Token &tok) {
  _tokens.push_back(tok);
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
std::size_t TokenCursor<Lexer, Token>::buffered_count() const noexcept {
  return _tokens.size();
}

template <typename Lexer, typename Token>
  requires std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>
void TokenCursor<Lexer, Token>::reclaim() {
  if (_pos == 0) return;
  if (_pos == _tokens.size()) {
    _tokens.clear();
    _pos = 0;
    if (_arena) _arena->reset();
  } else {
    // Shift any unconsumed lookahead tail to the front; skip arena reset while those tokens may reference it.
    _tokens.erase(_tokens.begin(), _tokens.begin() + static_cast<std::ptrdiff_t>(_pos));
    _pos = 0;
  }
}

} // namespace pepp::tc::lex
