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

#include "core/langs/c/lex/lexer_error.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

// Returns a graphic ASCII character as is, and any other byte as an octal escape (e.g., \1).
std::string char_or_octal_escape(char c) {
  if (c > ' ' && c <= '~') return std::string(1, c);
  else return fmt::format("\\{:o}", static_cast<u8>(c));
}

} // namespace

std::string to_string(LexError error, std::string_view text) {
  switch (error) {
  case LexError::StrayCharacter: return fmt::format("stray '{}' in program", char_or_octal_escape(text.front()));
  case LexError::InvalidIdentifier: return "invalid character in identifier";
  case LexError::UnclosedString: return "unclosed string literal";
  case LexError::InvalidString: return "invalid escape or character in string literal";
  case LexError::EmptyChar: return "empty character literal";
  case LexError::UnclosedChar: return "unclosed character literal";
  case LexError::InvalidChar: return "invalid character literal";
  }
  return {};
}

std::string_view to_string(IntLiteralError error) noexcept {
  switch (error) {
  case IntLiteralError::NotInteger: return "not an integer constant";
  case IntLiteralError::InvalidDigits: return "invalid digits in integer constant";
  case IntLiteralError::InvalidSuffix: return "invalid integer suffix";
  case IntLiteralError::TooLarge: return "integer constant is too large";
  }
  return {};
}

} // namespace pepp::tc::c
