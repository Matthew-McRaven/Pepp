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

#include "core/langs/c/lex/pp_number.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/identifier.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

std::size_t number_start_length(std::string_view text) noexcept {
  if (text.empty()) return 0;
  else if (bits::is_ascii_digit(text.front())) return 1;
  else if (text.size() > 1 && text.front() == '.' && bits::is_ascii_digit(text[1])) return 2;
  else return 0;
}

// Require an ASCII identifier character after a separator. The GNU dollar extension does not apply here.
bool at_digit_separator(std::string_view text, CStd standard) noexcept {
  return standard >= CStd::C23 && text.size() > 1 && text.front() == '\'' && bits::is_ascii_ident(text[1]);
}

// Returns the number of byte in the next portion of the number. Remaining text must be non-empty.
// If at the end of a number, return 0.
std::size_t pp_number_step(std::string_view text, char previous, CStd standard) noexcept {
  if (text.empty()) return 0;
  else if (const char c = text.front(); is_ident_char(c) || c == '.' || is_exponent_sign(c, previous)) return 1;
  else if (const auto ext = read_extended_char(text);
           ext && ext->code_point && is_extended_ident_continue(*ext->code_point))
    return ext->length;
  else return at_digit_separator(text, standard) ? 2 : 0;
}

} // namespace

std::size_t pp_number_length(std::string_view text, CStd standard) noexcept {
  std::size_t length = number_start_length(text);
  if (length == 0) return 0;
  while (const auto step = pp_number_step(text.substr(length), text[length - 1], standard)) length += step;
  return length;
}

} // namespace pepp::tc::c
