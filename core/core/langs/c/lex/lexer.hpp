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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>
#include "core/compile/lex/lexer_base.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

// The C89-C23 phase 1-3 tokenizer. Pull tokens with next_token().
class Lexer : public lex::LexerBase {
public:
  explicit Lexer(CompileContext &ctx);

  // Start lexing a file. Replaces any text being lexed.
  void open(support::SourceFileID file);
  // Start lexing a source string with no file. Its tokens carry the default, invalid SourceFileID, and their text lives in
  // the given arena.
  void open(std::string_view text, bts::ObjectArena &text_arena);
  // Returns the next token of the open text, or an Eof token once the text ends.
  Token next_token();

private:
  // Maps an offset in a spliced buffer to its physical row and column.
  class SpliceMap {
  public:
    // Start row 0 at offset 0.
    void reset();
    // Must be called with non-decreasing offsets.
    void add_line(std::size_t offset);
    // Returns the 0-based physical row of a spliced-buffer position.
    u32 row(std::size_t offset) const noexcept;
    // Returns the location of a spliced-buffer position, with row and column clamped to Location::MAX.
    support::Location location(u32 row, std::size_t offset) const noexcept;

  private:
    std::vector<std::size_t> _starts;
  };

  // The whitespace state before the next token.
  struct Leading {
    bool at_bol = true;
    bool has_space = false;
  };

  void open(support::SourceFileID file, std::string_view text, bts::ObjectArena &text_arena);
  void prepare_source(std::string_view raw, bts::ObjectArena &text_arena);
  // Skip whitespace and comments, recording whether a newline or space preceded the next token.
  void skip_trivia();
  void skip_line_comment();
  void skip_block_comment();
  Token read_token();
  // Returns the offset of the next unread character in the spliced text.
  std::size_t pos() const noexcept;
  // Move forward to an offset at or after the next unread character.
  void advance_to(std::size_t offset);
  char peek(std::size_t delta) const noexcept;
  std::string_view rest() const noexcept;
  // Returns the offset of a subslice of the text being lexed. The subslice must alias that text.
  std::size_t offset_of(std::string_view view) const noexcept;
  support::SourceLocation location(std::size_t start, std::size_t end) const noexcept;
  // Returns a token spanning part of the text, and clears the pending whitespace and line-start flags.
  Token make_token(lex::TokenCategory category, std::size_t start, std::size_t end);
  Token make_invalid(LexError error, std::size_t start, std::size_t end);
  Token make_punct(Punct punct, std::size_t start, std::size_t end);
  Token make_string(LiteralEncoding enc, std::size_t start, std::size_t end, std::string_view decoded);
  Token make_char(LiteralEncoding enc, std::size_t start, std::size_t end, u64 val);
  // Returns true if the cursor is at a C23 digit separator inside a pp-number.
  bool at_digit_separator() const noexcept;
  // Returns the length of the pp-number character at the cursor, or 0 if the number ends.
  std::size_t pp_number_step() const noexcept;
  Token read_pp_number();
  // Returns the string or character literal starting at the cursor, if any.
  std::optional<Token> read_literal();
  // Returns the identifier starting at the cursor, if any.
  std::optional<Token> read_ident();
  // Returns the string pool handle of a spelling, packed for Token::value. The handle is invalid if the spelling is
  // over 65535 bytes.
  u64 intern_spelling(std::string_view text);
  // Returns the punctuator starting at the cursor, if any.
  std::optional<Token> read_punct();
  Token read_string(std::size_t start, std::size_t quote_pos, LiteralEncoding enc);
  Token read_char(std::size_t start, std::size_t quote_pos, LiteralEncoding enc);

  CompileContext &_ctx;
  // Holds the spliced text and decoded strings that tokens point into.
  bts::ObjectArena *_text_arena;
  SpliceMap _splices;
  // The text after splicing and CRLF folding. Token::text slices it. Valid until CompileContext::reset().
  std::string_view _text;
  Leading _leading;
};

// Lex a text into tokens, omitting Eof. The arena holds the spliced text and the decoded strings.
std::vector<Token> lex_text(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena);
// Returns the only token of a text, or nullopt if the text lexes to none or to several. The token may be invalid.
std::optional<Token> lex_single_token(CompileContext &ctx, std::string_view text, bts::ObjectArena &text_arena);

} // namespace pepp::tc::c
