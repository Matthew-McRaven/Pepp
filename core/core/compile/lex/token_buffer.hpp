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

#include <cassert>
#include <concepts>
#include <cstddef>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/lex/token_header.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::lex {

template <typename Token>
concept BufferToken = std::is_base_of_v<TokenHeader, Token> && std::is_trivially_destructible_v<Token>;

// A token producer. Once the buffer holds none of its tokens, the buffer calls release_tokens() to free them.
template <typename Source, typename Token>
concept TokenSource = requires(Source &source) {
  { source.next_token() } -> std::same_as<Token *>;
  { source.release_tokens() } -> std::same_as<void>;
};

// A token stream with lookahead. A token stays valid until release() empties the buffer and the next peek() frees it.
template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
class TokenBuffer {
public:
  // An index into the buffer, for recovering a construct's tokens (e.g., a macro body).
  // Valid until the next release().
  struct TokenIndex {
    std::size_t value = 0;
  };

  // A position restored by rollback(), which also undoes the replace() and split() calls made since. commit() moves it
  // to the current position. Savepoints end last-in, first-out, and must not span advance_to(), since the source
  // cannot rewind.
  class Savepoint {
  public:
    explicit Savepoint(TokenBuffer &buffer);
    ~Savepoint();
    Savepoint(const Savepoint &) = delete;
    Savepoint &operator=(const Savepoint &) = delete;
    Savepoint(Savepoint &&other) noexcept;
    Savepoint &operator=(Savepoint &&) = delete;

    void rollback() noexcept;
    void commit() noexcept;
    TokenIndex token_index() const noexcept;

  private:
    TokenBuffer *_buffer;
    // The number of savepoints open when this one began.
    std::size_t _depth;
    std::size_t _pos;
    support::Location _loc;
    std::size_t _rewrite_count;
  };

  // A savepoint, releasing consumed tokens on destruction when no other savepoint is open. Scopes the tokens of one
  // construct (e.g., a statement) without an explicit release().
  class Checkpoint {
  public:
    explicit Checkpoint(TokenBuffer &buffer) : _buffer(buffer), _savepoint(std::in_place, buffer) {}
    ~Checkpoint() {
      _savepoint.reset();
      if (!_buffer.has_savepoints()) _buffer.release();
    }
    Checkpoint(const Checkpoint &) = delete;
    Checkpoint &operator=(const Checkpoint &) = delete;

    void rollback() noexcept { _savepoint->rollback(); }
    void commit() noexcept { _savepoint->commit(); }
    TokenIndex token_index() const noexcept { return _savepoint->token_index(); }

  private:
    TokenBuffer &_buffer;
    std::optional<Savepoint> _savepoint;
  };

  explicit TokenBuffer(Lexer &lexer);

  const Token &peek();
  // Consume and return the next token, valid until the peek() after an emptying release().
  const Token &advance();
  // Advance the end location past the input a sub-parser (e.g., expr::parse) reads directly.
  void advance_to(support::Location end) noexcept;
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
  // Copy a token into the buffer's arena, for replace() or split(). Call it after peek(), since a peek() after release()
  // empties the buffer frees every copy.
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
  };

  void release_stale_tokens();
  void rewrite(std::size_t ahead, std::span<Token *const> tokens);
  // Undo the newest rewrites until the given number remain.
  void undo_rewrites(std::size_t keep);

  Lexer &_lexer;
  // True while the source's tokens await freeing at the next peek(), so that advance() can return a reference.
  bool _tokens_stale = false;
  std::vector<Token *> _tokens;
  std::size_t _pos = 0;
  std::size_t _savepoints = 0;
  support::Location _end_location;
  // Rewrites made under a savepoint, oldest first. Cleared by release().
  std::vector<Rewrite> _rewrites;
  bts::ObjectArena _replacements;
};

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
TokenBuffer<Lexer, Token>::Savepoint::Savepoint(TokenBuffer &buffer)
    : _buffer(&buffer),
      _depth(buffer._savepoints++),
      _pos(buffer._pos),
      _loc(buffer._end_location),
      _rewrite_count(buffer._rewrites.size()) {}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
TokenBuffer<Lexer, Token>::Savepoint::~Savepoint() {
  if (_buffer) {
    assert(_buffer->_savepoints == _depth + 1 && "savepoints must end in last-in, first-out order");
    --_buffer->_savepoints;
  }
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
TokenBuffer<Lexer, Token>::Savepoint::Savepoint(Savepoint &&other) noexcept
        : _buffer(std::exchange(other._buffer, nullptr)),
      _depth(other._depth),
      _pos(other._pos),
      _loc(other._loc),
      _rewrite_count(other._rewrite_count) {}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::Savepoint::rollback() noexcept {
  _buffer->undo_rewrites(_rewrite_count);
  _buffer->_pos = _pos;
  _buffer->_end_location = _loc;
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::Savepoint::commit() noexcept {
  _pos = _buffer->_pos;
  _loc = _buffer->_end_location;
  _rewrite_count = _buffer->_rewrites.size();
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
typename TokenBuffer<Lexer, Token>::TokenIndex TokenBuffer<Lexer, Token>::Savepoint::token_index() const noexcept {
  return TokenIndex{_pos};
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
TokenBuffer<Lexer, Token>::TokenBuffer(Lexer &lexer) : _lexer(lexer) {}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::release_stale_tokens() {
  if (_tokens_stale && _tokens.empty()) {
    _lexer.release_tokens();
    _replacements.reset();
    _tokens_stale = false;
  }
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
const Token &TokenBuffer<Lexer, Token>::peek() {
  release_stale_tokens();
  if (_pos == _tokens.size()) _tokens.push_back(_lexer.next_token());
  return *_tokens[_pos];
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
const Token &TokenBuffer<Lexer, Token>::advance() {
  const Token &tok = peek();
  ++_pos;
  _end_location = tok.location.span.upper();
  return tok;
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::advance_to(support::Location end) noexcept {
  _end_location = end;
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
support::Location TokenBuffer<Lexer, Token>::end_location() const noexcept {
  return _end_location;
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenBuffer<Lexer, Token>::matched_after(TokenIndex index) const noexcept {
  if (index.value >= _pos) return {};
  return std::span<Token *const>(_tokens).subspan(index.value, _pos - index.value);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenBuffer<Lexer, Token>::matched() const noexcept {
  return std::span<Token *const>(_tokens).first(_pos);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
std::span<Token *const> TokenBuffer<Lexer, Token>::lookahead() const noexcept {
  return std::span<Token *const>(_tokens).subspan(_pos);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::push(Token *tok) {
  _tokens.push_back(tok);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
Token *TokenBuffer<Lexer, Token>::make_token(const Token &tok) {
  return _replacements.make<Token>(tok);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::replace(std::size_t ahead, Token *tok) {
  rewrite(ahead, std::span<Token *const>(&tok, 1));
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::split(std::size_t ahead, std::span<Token *const> tokens) {
  rewrite(ahead, tokens);
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::rewrite(std::size_t ahead, std::span<Token *const> tokens) {
  const std::size_t position = _pos + ahead;
  assert(position < _tokens.size() && "only a buffered lookahead token may be rewritten");
  // Without a savepoint nothing can roll back, so the log stays empty.
  if (_savepoints != 0) _rewrites.push_back({position, _tokens[position], tokens.size()});
  const auto at = _tokens.begin() + static_cast<std::ptrdiff_t>(position);
  _tokens.insert(_tokens.erase(at), tokens.begin(), tokens.end());
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::undo_rewrites(std::size_t keep) {
  while (_rewrites.size() > keep) {
    const Rewrite &entry = _rewrites.back();
    const auto first = _tokens.begin() + static_cast<std::ptrdiff_t>(entry.position);
    _tokens.insert(_tokens.erase(first, first + static_cast<std::ptrdiff_t>(entry.inserted)), entry.removed);
    _rewrites.pop_back();
  }
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
std::size_t TokenBuffer<Lexer, Token>::buffered_count() const noexcept {
  return _tokens.size();
}

template <typename Lexer, BufferToken Token>
  requires TokenSource<Lexer, Token>
void TokenBuffer<Lexer, Token>::release() {
  assert(_savepoints == 0 && "release() would invalidate a savepoint");
  _rewrites.clear();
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
