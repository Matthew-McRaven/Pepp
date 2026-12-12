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

#include "core/langs/c/lex/escape.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include "core/ds/utf8.hpp"

namespace pepp::tc::c {
namespace {

// Read digits from the front of the text, consuming them. Returns nullopt if there are none or the value is too large.
std::optional<u32> read_digits(std::string_view &input, u8 radix, u32 max,
                               std::size_t max_count = std::string_view::npos) noexcept {
  u64 value = 0;
  std::size_t count = 0;
  for (; count < max_count && !input.empty(); ++count) {
    const auto digit = bits::from_hex(input.front());
    if (!digit || *digit >= radix) break;
    // Saturate past max so that long digit runs cannot overflow.
    value = std::min<u64>(value * radix + *digit, u64{max} + 1);
    input.remove_prefix(1);
  }
  if (count == 0 || value > max) return std::nullopt;
  return static_cast<u32>(value);
}

// Read a braced digit run (e.g., {1F}) from the front of the text. Returns nullopt if it is malformed.
std::optional<u32> read_braced_digits(std::string_view &input, u8 radix, u32 max) noexcept {
  if (!input.starts_with('{')) return std::nullopt;
  input.remove_prefix(1);
  const auto value = read_digits(input, radix, max);
  if (!input.starts_with('}')) return std::nullopt;
  input.remove_prefix(1);
  return value;
}

// Read a \uXXXX, \UXXXXXXXX, or C23 \u{...} UCN after the backslash, or return nullopt if malformed.
std::optional<char32_t> read_ucn(std::string_view &input) noexcept {
  const bool short_form = input.starts_with('u');
  if (!short_form && !input.starts_with('U')) return std::nullopt;
  input.remove_prefix(1);

  std::optional<u32> value;
  if (short_form && input.starts_with('{')) {
    value = read_braced_digits(input, 16, 0x10FFFF);
  } else {
    const std::size_t digits = short_form ? 4 : 8;
    const auto before = input.size();
    value = read_digits(input, 16, std::numeric_limits<u32>::max(), digits);
    if (before - input.size() != digits) return std::nullopt;
  }
  if (!value || *value > 0x10FFFF || (*value >= 0xD800 && *value <= 0xDFFF)) return std::nullopt;
  return static_cast<char32_t>(*value);
}

// Call a visitor with each piece of an identifier's text, either one source byte or the UTF-8 form of one UCN.
template <typename Visit> void for_each_ident_piece(std::string_view text, Visit &&visit) {
  while (!text.empty()) {
    if (text.starts_with("\\u") || text.starts_with("\\U")) {
      auto after = text.substr(1);
      if (const auto ucn = read_ucn(after)) {
        std::array<char, 4> utf8;
        visit(std::string_view(utf8.data(), bts::encode_utf8(*ucn, utf8)));
        text = after;
        continue;
      }
    }
    visit(text.substr(0, 1));
    text.remove_prefix(1);
  }
}
} // namespace

std::optional<ExtendedChar> read_extended_char(std::string_view text) noexcept {
  if (text.starts_with("\\u") || text.starts_with("\\U")) {
    auto view = text.substr(1);
    const auto ucn = read_ucn(view);
    return ExtendedChar{ucn, static_cast<std::size_t>(view.data() - text.data()), true};
  }
  if (text.empty() || static_cast<u8>(text.front()) < 0x80) return std::nullopt;
  if (const auto decoded = bts::decode_utf8(text)) return ExtendedChar{decoded->code_point, decoded->length, false};
  return ExtendedChar{std::nullopt, 1, false};
}

std::optional<Escape> read_escape(std::string_view &input) noexcept {
  // A backslash at end of file is followed by the synthesized newline, which starts no escape.
  if (input.empty() || input.front() == '\n') return std::nullopt;
  if (input.starts_with('u') || input.starts_with('U')) {
    if (const auto ucn = read_ucn(input)) return Escape{*ucn, true};
    return std::nullopt;
  }

  constexpr u32 u32_max = std::numeric_limits<u32>::max();
  std::optional<u32> value;
  const char ch = input.front();
  if (input.starts_with("o{") || input.starts_with("x{")) {
    input.remove_prefix(1);
    value = read_braced_digits(input, ch == 'o' ? 8 : 16, u32_max);
  } else if (ch == 'x') {
    input.remove_prefix(1);
    value = read_digits(input, 16, u32_max);
  } else if (ch >= '0' && ch <= '7') {
    value = read_digits(input, 8, u32_max, 3);
  } else {
    input.remove_prefix(1);
    switch (ch) {
    case 'a': value = '\a'; break;
    case 'b': value = '\b'; break;
    case 't': value = '\t'; break;
    case 'n': value = '\n'; break;
    case 'v': value = '\v'; break;
    case 'f': value = '\f'; break;
    case 'r': value = '\r'; break;
    case 'e': value = 27; break;
    default: value = static_cast<u8>(ch); break;
    }
  }
  if (!value) return std::nullopt;
  return Escape{*value};
}

std::string_view decode_ucn_ident(bts::ObjectArena &arena, const Token &tok) {
  if (!tok.has_ucn()) return tok.text;
  std::size_t size = 0;
  for_each_ident_piece(tok.text, [&](std::string_view piece) { size += piece.size(); });

  char *const decoded = static_cast<char *>(arena.allocate(size, 1));
  char *out = decoded;
  for_each_ident_piece(tok.text, [&](std::string_view piece) { out = std::ranges::copy(piece, out).out; });
  return {decoded, size};
}

} // namespace pepp::tc::c
