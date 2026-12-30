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

#include "core/langs/c/lex/spliced_source.hpp"
#include <algorithm>
#include <cstring>
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc::c {
namespace {

constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";

// Return true after consuming LF, CRLF, or CR, each of which ends a line (C23 5.1.1.2p1, phase 1).
bool take_newline(std::string_view &raw) noexcept {
  if (!raw.starts_with('\n') && !raw.starts_with('\r')) return false;
  raw.remove_prefix(raw.starts_with("\r\n") ? 2 : 1);
  return true;
}

// Return the next byte of nonempty input, folding CR and CRLF to LF.
char read_source_byte(std::string_view &raw) noexcept {
  if (take_newline(raw)) return '\n';
  const char c = raw.front();
  raw.remove_prefix(1);
  return c;
}

// Returns true if the copying constructor would leave the text unchanged.
bool is_prepared(std::string_view raw) noexcept {
  return raw.ends_with('\n') && !raw.starts_with(byte_order_mark) && raw.find('\r') == raw.npos &&
         raw.find("\\\n") == raw.npos;
}

} // namespace

SplicedSource SplicedSource::borrow(std::string_view raw, bts::ObjectArena &text_arena) {
  if (!is_prepared(raw)) return SplicedSource(raw, text_arena);
  SplicedSource ret;
  ret._text = raw;
  for (auto newline = raw.find('\n'); newline != raw.npos; newline = raw.find('\n', newline + 1))
    ret._row_starts.push_back(newline + 1);
  return ret;
}

SplicedSource::SplicedSource(std::string_view raw, bts::ObjectArena &text_arena) {
  // Splicing and CRLF folding never grow the buffer, so +1 covers a synthesized trailing '\n'.
  auto *out = static_cast<char *>(text_arena.allocate(raw.size() + 1, 1));
  std::size_t len = 0;

  // Replace byte-order-mark with spaces while retaining the offset of the first non-BOM character.
  if (raw.starts_with(byte_order_mark)) {
    std::memset(out, ' ', byte_order_mark.size());
    len = byte_order_mark.size();
    raw.remove_prefix(byte_order_mark.size());
  }
  // Record the start of each physical row in the spliced text.
  while (!raw.empty()) {
    if (const char c = read_source_byte(raw); c == '\\' && take_newline(raw)) _row_starts.push_back(len);
    else {
      out[len++] = c;
      if (c == '\n') _row_starts.push_back(len);
    }
  }
  // Ensure the file ends in a trailing newline, required by C23 5.1.1.2. It also ends line comments and unclosed
  // string literals and character constants.
  if (len == 0 || out[len - 1] != '\n') {
    out[len++] = '\n';
    _row_starts.push_back(len);
  }
  _text = std::string_view(out, len);
}

std::size_t SplicedSource::row(std::size_t offset) const noexcept {
  // A splice can place several physical rows at one offset.
  const auto next = std::upper_bound(_row_starts.begin(), _row_starts.end(), offset);
  return static_cast<std::size_t>(next - _row_starts.begin() - 1);
}

support::Location SplicedSource::location(std::size_t row, std::size_t offset) const noexcept {
  const auto clamp = [](std::size_t value) {
    return static_cast<u32>(std::min<std::size_t>(value, support::Location::MAX));
  };
  return {clamp(row), clamp(offset - _row_starts[row])};
}

support::LocationInterval SplicedSource::interval(std::size_t begin, std::size_t end) const noexcept {
  // A token ending at a splice keeps its upper bound on the row of its last byte.
  const auto end_row = row(end > begin ? end - 1 : begin);
  return {location(row(begin), begin), location(end_row, end)};
}

} // namespace pepp::tc::c
