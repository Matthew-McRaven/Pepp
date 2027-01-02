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
 * Portions of this file are derived from slimcc (unicode.c) under the MIT License.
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

#include "core/ds/unicode/utf.hpp"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pepp::bts {
namespace {

// Returns the number of bytes in the shortest UTF-8 sequence for a code point.
constexpr u8 utf8_length(char32_t code_point) noexcept {
  if (code_point < 0x80) return 1;
  else if (code_point < 0x800) return 2;
  else return code_point < 0x10000 ? 3 : 4;
}

void check_scalar(char32_t code_point) {
  if (!is_valid_scalar(code_point)) throw std::logic_error("UTF encoder: code point is not a valid scalar");
}

} // namespace

std::optional<DecodedCodePoint> decode_utf8(std::string_view text) noexcept {
  if (text.empty()) return std::nullopt;
  const auto lead = static_cast<u8>(text.front());
  if (lead < 0x80) return DecodedCodePoint{lead, 1};

  // The first byte of a multibyte sequence gives its length as a run of 1 bits (Unicode Standard, Table 3-6).
  const std::size_t length = std::countl_one(lead);
  if (length < 2 || length > 4 || text.size() < length) return std::nullopt;
  const auto continuation = text.substr(1, length - 1);
  if (!std::ranges::all_of(continuation, is_continuation_byte)) return std::nullopt;

  char32_t code_point = lead & (0x7F >> length);
  for (const char byte : continuation) code_point = (code_point << 6) | (byte & 0x3F);
  if (!is_valid_scalar(code_point) || utf8_length(code_point) != length) return std::nullopt;
  return DecodedCodePoint{code_point, length};
}

CodeUnits encode_utf8(char32_t code_point) {
  check_scalar(code_point);
  // Indexed by sequence length (Unicode Standard, Table 3-6).
  static constexpr u8 lead_bits[] = {0, 0, 0xC0, 0xE0, 0xF0};
  CodeUnits ret{.count = utf8_length(code_point)};
  for (std::size_t i = ret.count - 1; i > 0; --i, code_point >>= 6) ret.units[i] = 0x80 | (code_point & 0x3F);
  ret.units[0] = lead_bits[ret.count] | code_point;
  return ret;
}

CodeUnits encode_utf16(char32_t code_point) {
  check_scalar(code_point);
  if (code_point < 0x10000) return {{code_point}, 1};
  // Unicode Standard, Table 3-5.
  const u32 offset = code_point - 0x10000;
  return {{0xD800 + (offset >> 10), 0xDC00 + (offset & 0x3FF)}, 2};
}

void append_utf8(std::string &out, char32_t code_point) {
  const auto encoded = encode_utf8(code_point);
  for (const u32 unit : encoded.view()) out.push_back(static_cast<char>(unit));
}

} // namespace pepp::bts
