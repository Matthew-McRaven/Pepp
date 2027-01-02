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
#include <optional>
#include <string>
#include <string_view>
#include "core/integers.h"

namespace pepp::tc::c {

// A multibyte UTF-8 sequence or a universal character name (UCN), possibly malformed.
struct ExtendedChar {
  // Unset if the sequence is malformed.
  std::optional<char32_t> code_point;
  // Source bytes of the character. At least 1.
  std::size_t length;
  bool is_ucn;
};

// Read a UTF-8 sequence or universal character name from the front. Returns nullopt if empty or a non-UCN ASCII
// character.
std::optional<ExtendedChar> read_extended_char(std::string_view text) noexcept;

// The value of one escape sequence. A code point for UCN, else a code unit.
struct Escape {
  u32 value;
  bool is_ucn = false;
};

enum class EscapeError : u8 {
  // The digits or braces do not fit the escape's syntax (e.g., \x without a digit).
  Malformed,
  // The character after the backslash starts no escape sequence (e.g., \q).
  Unknown,
};

// Read a C escape sequence, starting after the backslash.
std::expected<Escape, EscapeError> read_escape(std::string_view &input) noexcept;

// One element read while scanning a c-char-sequence or s-char-sequence.
struct LiteralElement {
  enum class Kind : u8 { Source, Escape, Ucn, BadSource, BadEscape, UnknownEscape };

  Kind kind;
  // A scalar for Source or Ucn, a code unit for Escape. Unused on errors.
  u32 value = 0;
  std::string_view text{};
};

// Consume one literal element, or return nullopt at EOF, newline, or the closing quote.
std::optional<LiteralElement> read_source_element(std::string_view &body, char quote) noexcept;

// Returns the first unknown escape sequence of a string literal or character constant, or an empty text if it has none.
std::string_view find_unknown_escape(std::string_view literal) noexcept;

// Append the text, adding a \ before each \ and ".
void append_escaped(std::string &out, std::string_view text);
// Return the text as a C string literal, escaping \ and ".
std::string quote_string(std::string_view text);

} // namespace pepp::tc::c
