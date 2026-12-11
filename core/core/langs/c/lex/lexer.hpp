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
#include <string_view>
#include <vector>
#include "core/compile/lex/lexer_base.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/lex/token_list.hpp"

namespace pepp::tc::c {

// The C89-C23 phase 1-3 tokenizer. Pull tokens with next_token(), or lex a whole text into an arena-allocated list.
class Lexer : public lex::LexerBase {
public:
  explicit Lexer(CompileContext &ctx);

  // Start lexing a file. Replaces any text being lexed.
  void open(support::SourceFileID file);
  // Start lexing a source string with no file. Its tokens carry the default, invalid SourceFileID. Their text lives in
  // long_arena(), or in the given arena.
  void open(std::string_view text);
  void open(std::string_view text, bts::ObjectArena &text_arena);
  // Fill a default-constructed token with the next lexeme of the open text, or Eof once the text ends.
  void lex_into(Token &out);
  // Returns the next token of the open text, or an Eof token once the text ends.
  Token next_token();

  // Lex a whole file or string into a list ending in TokenCategory::Eof.
  TokenList tokenize(support::SourceFileID file);
  TokenList tokenize(std::string_view text);
  TokenList tokenize(std::string_view text, bts::ObjectArena &text_arena);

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
  TokenList drain();
  void prepare_source(std::string_view raw, bts::ObjectArena &text_arena);
  // Skip whitespace and comments, recording whether a newline or space preceded the next token.
  void skip_trivia();
  void skip_line_comment();
  void skip_block_comment();
  void read_token(Token &out);
  // Returns the offset of the next unread character in the spliced text.
  std::size_t pos() const noexcept;
  // Move forward to an offset at or after the next unread character.
  void advance_to(std::size_t offset);
  char peek(std::size_t delta) const noexcept;
  std::string_view rest() const noexcept;
  // Returns the offset of a subslice of the text being lexed. The subslice must alias that text.
  std::size_t offset_of(std::string_view view) const noexcept;
  support::SourceLocation location(std::size_t start, std::size_t end) const noexcept;
  void make_token(Token &out, lex::TokenCategory category, std::size_t start, std::size_t end);
  void make_invalid(Token &out, LexError error, std::size_t start, std::size_t end);
  void make_punct(Token &out, Punct punct, std::size_t start, std::size_t end);
  void make_string(Token &out, LiteralEncoding enc, std::size_t start, std::size_t end, std::string_view decoded);
  void make_char(Token &out, LiteralEncoding enc, std::size_t start, std::size_t end, u64 val);
  // Returns true if the cursor is at a C23 digit separator inside a pp-number.
  bool at_digit_separator() const noexcept;
  // Returns the length of the pp-number character at the cursor, or 0 if the number ends.
  std::size_t pp_number_step() const noexcept;
  void read_pp_number(Token &out);
  // Fill the token and return true if a string or character literal starts at the cursor.
  bool try_read_literal(Token &out);
  // Fill the token and return true if an identifier starts at the cursor.
  bool try_read_ident(Token &out);
  // Fill the token and return true if a punctuator starts at the cursor.
  bool try_read_punct(Token &out);
  void read_string(Token &out, std::size_t start, std::size_t quote_pos, LiteralEncoding enc);
  void read_char(Token &out, std::size_t start, std::size_t quote_pos, LiteralEncoding enc);

  CompileContext &_ctx;
  // Holds the spliced text and decoded strings that tokens point into.
  bts::ObjectArena *_text_arena;
  SpliceMap _splices;
  // The text after splicing and CRLF folding. Token::text slices it. Valid until CompileContext::reset().
  std::string_view _text;
  Leading _leading;
};

} // namespace pepp::tc::c
