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
#include <expected>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/token.hpp"

namespace pepp::tc::c {

// The type of a bit-precise integer constant (e.g., 3wb has type _BitInt(3)).
struct BitIntType {
  u16 width;
  bool is_unsigned;
  bool operator==(const BitIntType &) const = default;
};

// The value and type of an integer constant.
struct IntLiteral {
  // Values above 2^64 - 1 are rejected, even with a wb suffix.
  u64 value;
  std::variant<IntKind, BitIntType> type;

  bool is_unsigned() const noexcept;
};

// Why a preprocessing number is not a valid integer constant.
enum class IntLiteralError : u8 {
  // The text is a floating constant or some other pp-number.
  NotInteger,
  // A digit is missing, out of range for the base, or next to a misplaced separator.
  InvalidDigits,
  InvalidSuffix,
  // No type of the target can represent the value.
  TooLarge,
};

// A non-owning intrusive token list whose last node is TokenCategory::Eof.
// tail points to the last non-Eof token, or nullptr when the list contains only Eof.
struct TokenList {
  Token *head = nullptr;
  Token *tail = nullptr;

  void push_back(Token *tok) noexcept {
    (tail ? tail->next : head) = tok;
    tail = tok;
  }
  // Links eof after the tail, leaves tail unchanged, and returns the head.
  Token *end_with(Token *eof) noexcept {
    (tail ? tail->next : head) = eof;
    return head;
  }
};

// Parses a preprocessing number as an integer constant whose type fits layout under options.std.
std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options) noexcept;

// Expands \u and \U universal character names in tok.text into UTF-8 in arena, or returns tok.text unchanged.
std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok);

// The C89-C23 phase 1-3 tokenizer producing arena-allocated Token lists.
class Lexer {
public:
  explicit Lexer(CompileContext &ctx);

  // Lexes file_id into an arena-allocated TokenList ending in TokenCategory::Eof.
  TokenList tokenize(support::SourceFileID file_id);

  // Lexes text that has no file. Its tokens carry the default, invalid SourceFileID.
  TokenList tokenize(std::string_view text);

private:
  // Maps an offset in a spliced buffer to its physical row and column.
  class LineMap {
  public:
    // Starts row 0 at offset 0.
    void reset();
    // Offsets must not decrease.
    void add_line(std::size_t offset);
    // Returns the 0-based physical row of offset.
    u32 row(std::size_t offset) const noexcept;
    // The column counts bytes from the row start. Row and column clamp to Location::MAX.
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
  // Returns the offset of view, which must slice _in.text.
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
