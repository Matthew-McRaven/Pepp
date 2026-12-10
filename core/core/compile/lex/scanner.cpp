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

#include "core/compile/lex/scanner.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {

Scanner::Scanner(support::SeekableData &&data, support::SourceFileID file) : _cursor(std::move(data)), _file(file) {}

bool Scanner::input_remains() const noexcept { return _cursor.input_remains(); }

const support::SeekableData &Scanner::cursor() const noexcept { return _cursor; }

void Scanner::resume_at(support::SeekableData cursor) { _cursor = std::move(cursor); }

void Scanner::skip_whitespace(bool skip_newlines) {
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

std::optional<std::string_view> Scanner::scan_block_comment() {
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

std::size_t Scanner::char_constant_length(std::string_view rest) noexcept {
  if (rest.size() < 3 || rest[0] != '\'') return 0;
  std::size_t len = 2;
  if (rest[1] == '\\') {
    if (std::string_view("bfvnrt\\0'\"").contains(rest[2])) len = 3;
    else if ((rest[2] == 'x' || rest[2] == 'X') && rest.size() >= 5 && bits::is_ascii_xdigit(rest[3]) &&
             bits::is_ascii_xdigit(rest[4]))
      len = 5;
    else return 0;
  } else if (rest[1] == '\'') return 0;
  return len < rest.size() && rest[len] == '\'' ? len + 1 : 0;
}

std::size_t Scanner::string_constant_length(std::string_view rest) noexcept {
  if (rest.empty() || rest[0] != '"') return 0;
  std::size_t len = 1;
  while (len < rest.size()) {
    if (rest[len] == '"') return len + 1;
    else if (rest[len] != '\\') ++len;
    else if (len + 1 < rest.size() && std::string_view("bvnrt\\0\"").contains(rest[len + 1])) len += 2;
    else if (len + 3 < rest.size() && (rest[len + 1] == 'x' || rest[len + 1] == 'X') &&
             bits::is_ascii_xdigit(rest[len + 2]) && bits::is_ascii_xdigit(rest[len + 3]))
      len += 4;
    else return 0;
  }
  return 0;
}

support::LocationInterval Scanner::since(support::Location start) const noexcept { return {start, _cursor.location()}; }

TokenHeader Scanner::make_header(TokenCategory category, support::Location start,
                                 std::string_view text) const noexcept {
  TokenHeader header;
  header.category = category;
  header.text = text;
  header.location = {_file, since(start)};
  return header;
}

} // namespace pepp::tc::lex
