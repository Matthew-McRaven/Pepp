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
#include <limits>
#include "core/ds/unicode/scalar.hpp"
#include "core/ds/unicode/utf8.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {
namespace {

// Read up to max_count digits from the front of the text, consuming them. Returns nullopt if there are none or the value
// exceeds max.
std::optional<u32> read_digits(std::string_view &input, bits::Radix radix, u32 max,
                               std::size_t max_count = std::string_view::npos) noexcept {
  const auto digits = input.substr(0, std::min(bits::digits_length(input, radix), max_count));
  if (digits.empty()) return std::nullopt;
  input.remove_prefix(digits.size());
  const auto value = bits::saturating_u64(digits, bits::base_of(radix));
  if (value > max) return std::nullopt;
  return static_cast<u32>(value);
}

// Read a braced digit run (e.g., {1F}) from the front of the text. Returns nullopt if it is malformed.
std::optional<u32> read_braced_digits(std::string_view &input, bits::Radix radix, u32 max) noexcept {
  if (!input.starts_with('{')) return std::nullopt;
  input.remove_prefix(1);
  const auto value = read_digits(input, radix, max);
  if (!input.starts_with('}')) return std::nullopt;
  input.remove_prefix(1);
  return value;
}

// Read a \uXXXX, \UXXXXXXXX or \u{...} (C2y) UCN after the backslash, or return nullopt if malformed.
std::optional<char32_t> read_ucn(std::string_view &input) noexcept {
  const bool short_form = input.starts_with('u');
  if (!short_form && !input.starts_with('U')) return std::nullopt;
  input.remove_prefix(1);

  constexpr auto hex = bits::Radix::Hexadecimal;
  constexpr auto u32_max = std::numeric_limits<u32>::max();
  const std::size_t digits = short_form ? 4 : 8;
  std::optional<u32> value;
  if (short_form && input.starts_with('{')) value = read_braced_digits(input, hex, u32_max);
  else if (bits::digits_length(input, hex) >= digits) value = read_digits(input, hex, u32_max, digits);
  if (!value) return std::nullopt;
  // As in the literals of GCC and Clang, accept characters below U+00A0 that C23 6.4.3p2 forbids.
  const auto code_point = static_cast<char32_t>(*value);
  return bts::is_valid_scalar(code_point) ? std::optional(code_point) : std::nullopt;
}

// Returns the byte for a one-letter escape, or nullopt if it is unknown.
std::optional<u8> c_escape_value(char letter) noexcept {
  if (const auto value = bits::simple_escape_value(letter)) return *value;
  // \a, \? and the GNU \e are absent from the shared table.
  else if (letter == 'a') return '\a';
  else if (letter == '?') return '?';
  else if (letter == 'e') return 27;
  else return std::nullopt;
}

} // namespace

std::optional<ExtendedChar> read_extended_char(std::string_view text) noexcept {
  if (text.starts_with("\\u") || text.starts_with("\\U")) {
    auto view = text.substr(1);
    const auto ucn = read_ucn(view);
    return ExtendedChar{ucn, static_cast<std::size_t>(view.data() - text.data()), true};
  } else if (text.empty() || static_cast<u8>(text.front()) < 0x80) return std::nullopt;
  else if (const auto decoded = bts::decode_utf8(text))
    return ExtendedChar{decoded->code_point, decoded->length, false};
  else return ExtendedChar{std::nullopt, 1, false};
}

namespace {
// helper to make read_escape more legible.
std::expected<Escape, EscapeError> unpack(std::optional<u32> value) {
  if (!value) return std::unexpected(EscapeError::Malformed);
  else return Escape{*value};
}

// Consume one element from a nonempty literal body.
LiteralElement read_element(std::string_view &body) noexcept {
  using Kind = LiteralElement::Kind;
  if (body.front() == '\\') {
    const auto unread_body = body;
    body.remove_prefix(1);
    const auto escape = read_escape(body);
    const auto text = unread_body.substr(0, unread_body.size() - body.size());
    if (!escape)
      return {.kind = escape.error() == EscapeError::Unknown ? Kind::UnknownEscape : Kind::BadEscape, .text = text};
    return {escape->is_ucn ? Kind::Ucn : Kind::Escape, escape->value, text};
  }
  const auto decoded = bts::decode_utf8(body);
  const auto text = body.substr(0, decoded ? decoded->length : 1);
  body.remove_prefix(text.size());
  if (!decoded) return {.kind = Kind::BadSource, .text = text};
  return {Kind::Source, decoded->code_point, text};
}
} // namespace

std::expected<Escape, EscapeError> read_escape(std::string_view &input) noexcept {
  constexpr u32 u32_max = std::numeric_limits<u32>::max();

  // A backslash at end of file is treated as-if followed by a newline.
  if (input.empty() || input.front() == '\n') return std::unexpected(EscapeError::Malformed);
  else if (input.starts_with('u') || input.starts_with('U')) {
    if (const auto ucn = read_ucn(input)) return Escape{*ucn, true};
    else return std::unexpected(EscapeError::Malformed);
  } else if (const char ch = input.front(); input.starts_with("o{") || input.starts_with("x{")) {
    input.remove_prefix(1);
    return unpack(read_braced_digits(input, ch == 'o' ? bits::Radix::Octal : bits::Radix::Hexadecimal, u32_max));
  } else if (ch == 'x') {
    input.remove_prefix(1);
    return unpack(read_digits(input, bits::Radix::Hexadecimal, u32_max));
  } else if (ch >= '0' && ch <= '7') {
    return unpack(read_digits(input, bits::Radix::Octal, u32_max, 3));
  } else {
    input.remove_prefix(1);
    if (const auto value = c_escape_value(ch)) return Escape{*value};
    else return std::unexpected(EscapeError::Unknown);
  }
}

std::optional<LiteralElement> read_source_element(std::string_view &body, char quote) noexcept {
  if (body.empty() || body.front() == '\n' || body.front() == quote) return std::nullopt;
  return read_element(body);
}

std::string_view find_unknown_escape(std::string_view literal) noexcept {
  const auto open = literal.find_first_of("'\"");
  if (open == std::string_view::npos) return {};
  auto body = literal.substr(open + 1);
  while (const auto element = read_source_element(body, literal[open]))
    if (element->kind == LiteralElement::Kind::UnknownEscape) return element->text;
  return {};
}

void append_escaped(std::string &out, std::string_view text) {
  for (const char c : text) {
    if (c == '\\' || c == '"') out.push_back('\\');
    out.push_back(c);
  }
}

std::string quote_string(std::string_view text) {
  std::string out = "\"";
  append_escaped(out, text);
  out.push_back('"');
  return out;
}

} // namespace pepp::tc::c
