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
#include <string>
#include <string_view>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/token.hpp"

namespace pepp::tc::c {

// A non-owning intrusive token list whose last node is TokenCategory::Eof. Its tail is null if only Eof is present.
struct TokenList {
  Token *head = nullptr;
  Token *tail = nullptr;

  void push_back(Token *tok) noexcept {
    (tail ? tail->next : head) = tok;
    tail = tok;
  }
  // Link an Eof token after the tail without changing the tail, and return the head.
  Token *end_with(Token *eof) noexcept {
    (tail ? tail->next : head) = eof;
    return head;
  }
};

// Expand the \u and \U universal character names of an identifier into UTF-8 in the arena, or return its text
// unchanged.
std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok);

// The C89-C23 phase 1-3 tokenizer producing arena-allocated Token lists.
class Lexer {
public:
  explicit Lexer(CompileContext &ctx);

  // Lex a file into an arena-allocated TokenList ending in TokenCategory::Eof.
  TokenList tokenize(support::SourceFileID file_id);

  // Lex a source string with no file. Its tokens carry the default, invalid SourceFileID.
  TokenList tokenize(std::string_view text);

private:
  // Maps an offset in a spliced buffer to its physical row and column.
  class LineMap {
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

  // The state of one lex call.
  struct Input {
    support::SourceFileID file;
    // Arena memory sliced by Token::text. Valid until CompileContext::reset().
    std::string_view text;
    std::size_t pos = 0;
    bool at_bol = true;
    bool has_space = false;
  };

  TokenList lex(support::SourceFileID file_id, std::string_view text);
  void prepare_source(std::string_view raw);
  TokenList run();
  char peek(std::size_t delta) const noexcept;
  std::string_view rest() const noexcept;
  // Returns the offset of a subslice of the text being lexed. The subslice must alias that text.
  std::size_t offset_of(std::string_view view) const noexcept;
  support::SourceLocation location(std::size_t start, std::size_t end) const noexcept;
  Token *make_token(lex::TokenCategory category, std::size_t start, std::size_t end);
  Token *make_invalid(LexError error, std::size_t start, std::size_t end);
  Token *make_punct(Punct punct, std::size_t start, std::size_t end);
  Token *make_string(LiteralEncoding enc, std::size_t start, std::size_t end, std::string_view decoded);
  Token *make_char(LiteralEncoding enc, std::size_t start, std::size_t end, u64 val);
  Token *read_pp_number();
  Token *try_read_literal();
  Token *try_read_ident();
  Token *try_read_punct();
  Token *read_string(std::size_t start, std::size_t quote_pos, LiteralEncoding enc);
  Token *read_char(std::size_t start, std::size_t quote_pos, LiteralEncoding enc);

  CompileContext &_ctx;
  LineMap _lines;
  Input _in;
};

} // namespace pepp::tc::c
