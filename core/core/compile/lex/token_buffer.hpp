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
#include <exception>
#include <limits>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/lex/token_header.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::lex {

template <typename Token>
concept BufferToken = std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>;

// A token producer whose arena also stores replacement tokens.
template <typename Source, typename Token>
concept TokenSource = requires(Source &source) {
  { source.next_token() } -> std::same_as<Token *>;
  { source.token_arena() } -> std::same_as<bts::ObjectArena &>;
  { source.release_tokens() } -> std::same_as<void>;
};

// A token stream with lookahead. A token stays valid until release() empties the buffer and the next peek() frees it.
template <BufferToken Token, TokenSource<Token> Lexer>
class TokenBuffer {
public:
  class Savepoint;
  class Checkpoint;

  // An index into the buffer, for recovering a construct's tokens (e.g., a macro body).
  // Valid until the next release().
  class TokenIndex {
    friend class TokenBuffer;
    friend class Savepoint;
    explicit TokenIndex(std::size_t value) : _value(value) {}
    std::size_t _value;
  };

  explicit TokenBuffer(Lexer &lexer);
  TokenBuffer(const TokenBuffer &) = delete;
  TokenBuffer &operator=(const TokenBuffer &) = delete;

  const Token &peek();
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
  // Call after peek() so the source cannot reclaim the copy before replace() or split() uses it.
  Token *make_token(const Token &tok);
  // Replace the buffered lookahead token the given distance ahead (0 is the next one). Unlike editing a token's fields
  // in place, rollback() undoes this replacement.
  void replace(std::size_t ahead, Token *tok);
  // Replace the buffered lookahead token the given distance ahead with several (e.g., '>>' becomes two '>'), or with
  // none. The span must not alias lookahead() or matched().
  void split(std::size_t ahead, std::span<Token *const> tokens);
  std::size_t buffered_count() const noexcept;
  bool has_savepoints() const noexcept { return _savepoints != 0; }
  // Drop the consumed tokens, and mark the source's tokens for freeing at the next peek() if none are buffered ahead.
  // Call it at a boundary (e.g., the end of a line). No savepoint may be open.
  void release();

private:
  // One rewrite, undone by putting the removed token back over the inserted ones.
  struct Rewrite {
    std::size_t position;
    Token *removed;
    std::size_t inserted;
    // A new rewrite at the same log index must have a different ID.
    std::size_t id;
  };

  void release_stale_tokens();
  void rewrite(std::size_t ahead, std::span<Token *const> tokens);
  // Undo the newest rewrites until the given number remain.
  void undo_rewrites(std::size_t keep) noexcept;

  Lexer &_lexer;
  // True while the source's tokens await freeing at the next peek(), so that advance() can return a reference.
  bool _tokens_stale = false;
  std::vector<Token *> _tokens;
  std::size_t _pos = 0;
  // A failed close blocks token release until the buffer is discarded.
  static constexpr auto invalid_savepoint_depth = std::numeric_limits<std::size_t>::max();
  std::size_t _savepoints = 0;
  support::Location _end_location;
  // Rewrites made under a savepoint, oldest first. Cleared by release().
  std::vector<Rewrite> _rewrites;
  std::size_t _last_rewrite_id = 0;
};

// A rollback boundary. Savepoints close in reverse order of creation.
// An out-of-order close throws std::logic_error outside stack unwinding.
// After a failed close, let surviving savepoints close before discarding the buffer.
template <BufferToken Token, TokenSource<Token> Lexer>
class TokenBuffer<Token, Lexer>::Savepoint {
  friend class Checkpoint;

public:
  explicit Savepoint(TokenBuffer &buffer) : _buffer(&buffer), _depth(buffer._savepoints) {
    if (_depth == invalid_savepoint_depth) throw std::logic_error("Cannot open a savepoint after a failed close");
    commit();
    ++buffer._savepoints;
  }

  ~Savepoint() noexcept(false) { close(); }

  Savepoint(const Savepoint &) = delete;
  Savepoint &operator=(const Savepoint &) = delete;
  Savepoint(Savepoint &&other) noexcept
      : _buffer(std::exchange(other._buffer, nullptr)),
        _depth(other._depth),
        _pos(other._pos),
        _loc(other._loc),
        _rewrite_count(other._rewrite_count),
        _rewrite_id(other._rewrite_id) {}
  Savepoint &operator=(Savepoint &&) = delete;

  // Throws if an earlier rollback discarded the rewrite history saved here.
  void rollback() {
    const auto &rewrites = _buffer->_rewrites;
    if (_rewrite_count > rewrites.size() || (_rewrite_count != 0 && rewrites[_rewrite_count - 1].id != _rewrite_id))
      throw std::logic_error("Cannot roll back a savepoint with discarded rewrites");
    _buffer->undo_rewrites(_rewrite_count);
    _buffer->_pos = _pos;
    _buffer->_end_location = _loc;
  }

  // Move the rollback boundary to the current position.
  void commit() noexcept {
    _pos = _buffer->_pos;
    _loc = _buffer->_end_location;
    _rewrite_count = _buffer->_rewrites.size();
    _rewrite_id = _rewrite_count == 0 ? 0 : _buffer->_rewrites.back().id;
  }

  TokenIndex token_index() const noexcept { return TokenIndex(_pos); }

private:
  void close() {
    auto *buffer = std::exchange(_buffer, nullptr);
    if (!buffer || buffer->_savepoints == invalid_savepoint_depth) return;
    if (buffer->_savepoints == _depth + 1) {
      --buffer->_savepoints;
      return;
    }
    buffer->_savepoints = invalid_savepoint_depth;
    if (std::uncaught_exceptions() == 0)
      throw std::logic_error("Savepoints must close in reverse order of creation");
  }

  TokenBuffer *_buffer;
  std::size_t _depth;
  std::size_t _pos;
  support::Location _loc;
  std::size_t _rewrite_count;
  std::size_t _rewrite_id;
};

// A savepoint that releases consumed tokens when it closes the outermost scope.
template <BufferToken Token, TokenSource<Token> Lexer>
class TokenBuffer<Token, Lexer>::Checkpoint {
public:
  explicit Checkpoint(TokenBuffer &buffer) : _buffer(buffer), _savepoint(buffer) {}
  ~Checkpoint() noexcept(false) {
    _savepoint.close();
    if (!_buffer.has_savepoints()) _buffer.release();
  }
  Checkpoint(const Checkpoint &) = delete;
  Checkpoint &operator=(const Checkpoint &) = delete;

  void rollback() { _savepoint.rollback(); }
  void commit() noexcept { _savepoint.commit(); }
  TokenIndex token_index() const noexcept { return _savepoint.token_index(); }

private:
  TokenBuffer &_buffer;
  Savepoint _savepoint;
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

template <BufferToken Token, TokenSource<Token> Lexer>
const Token &TokenBuffer<Token, Lexer>::peek() {
  release_stale_tokens();
  if (_pos == _tokens.size()) _tokens.push_back(_lexer.next_token());
  return *_tokens[_pos];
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
Token *TokenBuffer<Token, Lexer>::make_token(const Token &tok) {
  return _lexer.token_arena().template make<Token>(tok);
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::replace(std::size_t ahead, Token *tok) {
  rewrite(ahead, std::span<Token *const>(&tok, 1));
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::split(std::size_t ahead, std::span<Token *const> tokens) {
  rewrite(ahead, tokens);
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::rewrite(std::size_t ahead, std::span<Token *const> tokens) {
  if (ahead >= _tokens.size() - _pos) throw std::out_of_range("Only buffered lookahead tokens may be rewritten");
  const std::size_t position = _pos + ahead;
  if (has_savepoints()) {
    if (_last_rewrite_id == std::numeric_limits<std::size_t>::max())
      throw std::overflow_error("Token rewrite IDs exhausted");
    _rewrites.push_back({position, _tokens[position], tokens.size(), ++_last_rewrite_id});
  }
  const auto at = _tokens.begin() + static_cast<std::ptrdiff_t>(position);
  _tokens.insert(_tokens.erase(at), tokens.begin(), tokens.end());
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::undo_rewrites(std::size_t keep) noexcept {
  while (_rewrites.size() > keep) {
    const Rewrite &entry = _rewrites.back();
    const auto first = _tokens.begin() + static_cast<std::ptrdiff_t>(entry.position);
    _tokens.insert(_tokens.erase(first, first + static_cast<std::ptrdiff_t>(entry.inserted)), entry.removed);
    _rewrites.pop_back();
  }
}

template <BufferToken Token, TokenSource<Token> Lexer>
std::size_t TokenBuffer<Token, Lexer>::buffered_count() const noexcept {
  return _tokens.size();
}

template <BufferToken Token, TokenSource<Token> Lexer>
void TokenBuffer<Token, Lexer>::release() {
  if (has_savepoints()) throw std::logic_error("Cannot release tokens with an open savepoint or after a failed close");
  _rewrites.clear();
  _last_rewrite_id = 0;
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

} // namespace pepp::tc::lex
