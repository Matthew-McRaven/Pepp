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

#include "core/compile/lex/lexer_base.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {

LexerBase::LexerBase(support::SeekableData &&data, support::SourceFileID file)
    : _cursor(std::move(data)), _file(file) {}

support::SourceFileID LexerBase::file() const noexcept { return _file; }

bool LexerBase::input_remains() const noexcept { return _cursor.input_remains(); }

const support::SeekableData &LexerBase::cursor() const noexcept { return _cursor; }

std::string_view LexerBase::view(support::LocationInterval interval) const noexcept { return _cursor.view(interval); }

support::SeekableData LexerBase::first_character() const noexcept {
  auto text = _cursor;
  while (text.input_remains() && bits::is_ascii_space(text.peek())) {
    const bool newline = text.peek() == '\n';
    text.skip(1);
    if (newline) text.newline();
  }
  return text;
}

void LexerBase::resume_at(support::SeekableData cursor) { _cursor = std::move(cursor); }

void LexerBase::skip_whitespace(bool skip_newlines) {
  _cursor.skip(0);
  while (_cursor.input_remains()) {
    const char next = _cursor.peek();
    if (next == ' ' || next == '\t') {
      _cursor.skip(1);
    } else if (skip_newlines && next == '\r') {
      _cursor.skip(1);
    } else if (skip_newlines && next == '\n') {
      _cursor.skip(1);
      _cursor.newline();
    } else {
      break;
    }
  }
}

std::optional<std::string_view> LexerBase::scan_block_comment() {
  const auto rest = _cursor.rest();
  const auto close = rest.find("*/", 2);
  const auto len = close == std::string_view::npos ? rest.size() : close + 2;
  // Advance one character at a time so embedded newlines update the cursor row and column.
  for (std::size_t i = 0; i < len; ++i) {
    const char ch = _cursor.peek();
    _cursor.advance(1);
    if (ch == '\n') _cursor.newline();
  }
  if (close == std::string_view::npos) return std::nullopt;
  const auto text = _cursor.select();
  return text.substr(2, text.size() - 4);
}

support::LocationInterval LexerBase::since(support::Location start) const noexcept {
  return {start, _cursor.location()};
}

std::string_view LexerBase::text_since(const support::SeekableData &start) const noexcept {
  return _cursor.view_between(start.end(), _cursor.end());
}

TokenHeader LexerBase::make_header(TokenCategory category, support::Location start,
                                   std::string_view text) const noexcept {
  return make_header(category, since(start), text);
}

TokenHeader LexerBase::make_header(TokenCategory category, support::LocationInterval interval,
                                   std::string_view text) const noexcept {
  TokenHeader header;
  header.category = category;
  header.text = text;
  header.location = {_file, interval};
  return header;
}

void LexerWithArena::release_tokens() noexcept { _token_arena.reset(); }

} // namespace pepp::tc::lex
