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
#include "core/ds/unicode/utf8.hpp"
#include "core/ds/unicode/xid.hpp"
#include "core/langs/c/lex/escape.hpp"

namespace pepp::tc::c {
namespace {
// Returns true if the character may continue an identifier. C23 6.4.3p2 forbids a UCN for a character below U+00A0.
bool is_ident_continue(const ExtendedChar &ext) noexcept {
  return ext.code_point && bts::is_xid_continue(*ext.code_point) && (!ext.is_ucn || *ext.code_point >= 0xA0);
}
} // namespace

ScannedIdentifier scan_identifier(std::string_view text) noexcept {
  if (text.empty() || bits::is_ascii_digit(text.front())) return {0, false, true};
  std::size_t length = 0;
  bool has_ucn = false, valid = true;
  std::string_view invalid_ucn;
  while (length < text.size()) {
    if (is_ident_char(text[length])) ++length;
    else if (const auto ext = read_extended_char(text.substr(length))) {
      // Accept any normalization form, although C23 6.4.2.1p3 requires Form C.
      const bool is_allowed = is_ident_continue(*ext);
      if (!is_allowed && ext->is_ucn && ext->code_point && invalid_ucn.empty())
        invalid_ucn = text.substr(length, ext->length);
      if (!is_allowed || (length == 0 && !bts::is_xid_start(*ext->code_point))) valid = false;
      has_ucn |= ext->is_ucn, length += ext->length;
    } else break;
  }
  return {length, has_ucn, valid, invalid_ucn};
}

std::string expand_ucns(std::string_view text) {
  std::string out;
  while (!text.empty()) {
    if (text.starts_with("\\u") || text.starts_with("\\U")) {
      if (const auto ucn = read_extended_char(text);
          ucn && ucn->code_point && bts::append_utf8(out, *ucn->code_point)) {
        text.remove_prefix(ucn->length);
        continue;
      }
    }
    out.push_back(text.front());
    text.remove_prefix(1);
  }
  return out;
}

std::string_view strip_underscores(std::string_view name) noexcept {
  if (name.size() > 4 && name.starts_with("__") && name.ends_with("__")) return name.substr(2, name.size() - 4);
  else return name;
}

} // namespace pepp::tc::c
