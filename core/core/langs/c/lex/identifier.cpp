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

#include "core/langs/c/lex/identifier.hpp"
#include <algorithm>
#include <array>
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/unicode/code_point_range.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/ds/unicode/xid.hpp"
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {
namespace {

// Additional identifier characters accepted by C.
// clang-format off
constexpr bts::CodePointRange math_start[] = {
  {0x2202, 0x2202},   {0x2207, 0x2207},   {0x221E, 0x221E},   {0x1D6C1, 0x1D6C1},
  {0x1D6DB, 0x1D6DB}, {0x1D6FB, 0x1D6FB}, {0x1D715, 0x1D715}, {0x1D735, 0x1D735},
  {0x1D74F, 0x1D74F}, {0x1D76F, 0x1D76F}, {0x1D789, 0x1D789}, {0x1D7A9, 0x1D7A9},
  {0x1D7C3, 0x1D7C3},
};

constexpr bts::CodePointRange math_cont[] = {
  {0xB2, 0xB3}, {0xB9, 0xB9}, {0x2070, 0x2070}, {0x2074, 0x207E}, {0x2080, 0x208E},
};
// clang-format on

static_assert(bts::are_sorted_disjoint(math_start));
static_assert(bts::are_sorted_disjoint(math_cont));

} // namespace

bool is_extended_ident_start(char32_t code_point) noexcept {
  return bts::is_xid_start(code_point) || bts::contains_code_point(math_start, code_point);
}

bool is_extended_ident_continue(char32_t code_point) noexcept {
  return bts::is_xid_continue(code_point) || bts::contains_code_point(math_start, code_point) ||
         bts::contains_code_point(math_cont, code_point);
}

ScannedIdentifier scan_identifier(std::string_view text) noexcept {
  if (text.empty() || bits::is_ascii_digit(text.front())) return {0, false, true};
  std::size_t length = 0;
  bool has_ucn = false, valid = true;
  while (length < text.size()) {
    if (is_ident_char(text[length])) ++length;
    else if (const auto ext = read_extended_char(text.substr(length))) {
      const auto is_allowed = length == 0 ? is_extended_ident_start : is_extended_ident_continue;
      if (!ext->code_point || !is_allowed(*ext->code_point)) valid = false;
      has_ucn |= ext->is_ucn, length += ext->length;
    } else break;
  }
  return {length, has_ucn, valid};
}

// TODO: avoid the temporary std::string by writing straight into the caller's arena.
std::string expand_ucns(std::string_view text) {
  std::string out;
  while (!text.empty()) {
    if (text.starts_with("\\u") || text.starts_with("\\U")) {
      if (const auto ucn = read_extended_char(text); ucn && ucn->code_point) {
        std::array<char, 4> utf8;
        out.append(utf8.data(), bts::encode_utf8(*ucn->code_point, utf8));
        text.remove_prefix(ucn->length);
        continue;
      }
    }
    out.push_back(text.front());
    text.remove_prefix(1);
  }
  return out;
}

std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok) {
  if (!tok.has_ucn()) return tok.text;
  const auto expanded = expand_ucns(tok.text);
  char *const decoded = static_cast<char *>(arena.allocate(expanded.size(), 1));
  std::ranges::copy(expanded, decoded);
  return {decoded, expanded.size()};
}

} // namespace pepp::tc::c
