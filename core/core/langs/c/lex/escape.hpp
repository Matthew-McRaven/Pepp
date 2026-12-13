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
#include <string>
#include <string_view>
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

// Returns true for ASCII identifier characters, including the GNU $ extension.
constexpr bool is_ident_char(char c) noexcept { return bits::is_ascii_ident(c) || c == '$'; }

// Classify decoded UTF-8 and UCN characters at the start of an identifier.
bool is_extended_ident_start(char32_t code_point) noexcept;
// Classify decoded UTF-8 and UCN characters after the start of an identifier.
bool is_extended_ident_continue(char32_t code_point) noexcept;

// A UTF-8 sequence or universal character name (UCN) in lieu of a normal identifier.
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

// Read a C escape sequence, starting after the backslash. Returns nullopt if malformed.
std::optional<Escape> read_escape(std::string_view &input) noexcept;

// One element read while scanning a c-char-sequence or s-char-sequence.
struct LiteralElement {
  enum class Kind : u8 { Source, Escape, Ucn, BadSource, BadEscape };

  Kind kind;
  // A scalar for Source or Ucn, a code unit for Escape. Unused on errors.
  u32 value = 0;
  std::string_view text{};
};

// Consume one literal element, or return nullopt at EOF, newline, or the closing quote.
std::optional<LiteralElement> read_source_element(std::string_view &body, char quote) noexcept;

// Returns an identifier's text, replacing UCNs with UTF-8 form.
std::string expand_ucns(std::string_view text);

// Expand the \u and \U universal character names of an identifier into UTF-8 in the arena. If not UCN, return its text
// unchanged.
std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok);

} // namespace pepp::tc::c
