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

#include <optional>
#include <string_view>
#include <utility>
#include "core/compile/lex/token_header.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::lex {

// A share base between all lexical analyzers across the project.
class LexerBase {
public:
  explicit LexerBase(support::SeekableData &&data, support::SourceFileID file = {});

  support::SourceFileID file() const noexcept;
  bool input_remains() const noexcept;
  const support::SeekableData &cursor() const noexcept;
  // Slice the cursor's input using its row and byte-column coordinates.
  std::string_view view(support::LocationInterval interval) const noexcept;
  // Returns a copy of the cursor moved to the first non-whitespace character, counting newlines as whitespace. Block
  // comments are not skipped.
  support::SeekableData first_character() const noexcept;
  // Reposition the cursor after a sub-parser (e.g., expr::parse) consumes input directly.
  void resume_at(support::SeekableData cursor);

protected:
  // Advance past horizontal whitespace, and also past \r and \n unless the caller keeps newlines.
  void skip_whitespace(bool skip_newlines = true);
  // Advance past a /* ... */ block comment and return its interior text. If it is unclosed, consume to EOF and return
  // nothing.
  std::optional<std::string_view> scan_block_comment();
  support::LocationInterval since(support::Location start) const noexcept;
  // Returns the text from start to the current cursor. Slices by byte offset to avoid O(n) scanning of newlines
  std::string_view text_since(const support::SeekableData &start) const noexcept;
  TokenHeader make_header(TokenCategory category, support::Location start, std::string_view text) const noexcept;
  TokenHeader make_header(TokenCategory category, support::LocationInterval interval,
                          std::string_view text) const noexcept;

  support::SeekableData _cursor;
  support::SourceFileID _file;
};

// Subclass which contains a private arena allocator for tokens.
template <BufferToken Token> class LexerWithArena : public LexerBase {
public:
  using LexerBase::LexerBase;

  bts::ObjectArena &token_arena() noexcept { return _token_arena; }
  // All tokens are invalidated. A TokenBuffer will call this after discarding its local copies.
  void release_tokens() noexcept { _token_arena.reset(); }
  // Resume lexing where a sub-parser stopped, and return a placeholder token for the text it consumed. That token is
  // valid until release_tokens() frees it.
  Token *resume_after(support::SeekableData after, const support::SeekableData &start) {
    resume_at(std::move(after));
    return _token_arena.make<Token>(
        make_token(TokenCategory::ExpressionPlaceholder, start.location(), text_since(start)));
  }

protected:
  // Returns a token spanning from the given location to the cursor.
  Token make_token(TokenCategory category, support::Location start, std::string_view text) const noexcept {
    Token tok;
    static_cast<TokenHeader &>(tok) = make_header(category, start, text);
    return tok;
  }
  // Consume the given number of characters, and return a token with the text from the last skip() to the cursor.
  Token take(TokenCategory category, std::size_t length) {
    const auto start = _cursor.location();
    _cursor.advance(length);
    return make_token(category, start, _cursor.select());
  }

private:
  bts::ObjectArena _token_arena;
};

} // namespace pepp::tc::lex
