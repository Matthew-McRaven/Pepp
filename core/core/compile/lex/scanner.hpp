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
#include "core/compile/lex/token_header.hpp"
#include "core/compile/source/seekable.hpp"

namespace pepp::tc::lex {

// The non-virtual cursor and span helper shared by pull-based lexers.
// Mix-in for asmb/ucode/ldscript lexers to provide manage position within the input text.
// TODO: remove old buffer/ALexer/pure-virtual tokens.
class Scanner {
public:
  explicit Scanner(support::SeekableData &&data, support::SourceFileID file = {});

  bool input_remains() const noexcept;
  const support::SeekableData &cursor() const noexcept;
  // Reposition the cursor after a sub-parser (e.g., expr::parse) consumes input directly.
  void resume_at(support::SeekableData cursor);

protected:
  // Advance past horizontal whitespace. When skip_newlines is true, also skip \r and \n.
  void skip_whitespace(bool skip_newlines = true);
  // Advance past a /* ... */ block comment, returning the interior text or nullopt if unclosed (consuming to EOF).
  std::optional<std::string_view> scan_block_comment();
  // Returns the length of the quoted character constant at the start of rest, or 0 if there is none.
  static std::size_t char_constant_length(std::string_view rest) noexcept;
  // Returns the length of the quoted string constant at the start of rest, or 0 if there is none. The constant may span
  // lines.
  static std::size_t string_constant_length(std::string_view rest) noexcept;
  support::LocationInterval since(support::Location start) const noexcept;
  TokenHeader make_header(TokenCategory category, support::Location start, std::string_view text) const noexcept;

  support::SeekableData _cursor;
  support::SourceFileID _file;
};

} // namespace pepp::tc::lex
