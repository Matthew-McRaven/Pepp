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

#include "core/ds/unicode/utf8.hpp"
#include <array>
#include "core/integers.h"

namespace pepp::bts {
namespace {

constexpr bool is_valid_scalar(char32_t c) noexcept { return c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF); }

} // namespace

std::optional<DecodedCodePoint> decode_utf8(std::string_view input) noexcept {
  if (input.empty()) return std::nullopt;
  const auto b0 = static_cast<u8>(input[0]);
  if (b0 < 0x80) return DecodedCodePoint{static_cast<char32_t>(b0), 1};

  std::size_t len = 0;
  char32_t c = 0;
  // Smallest valid code-point for a given length. Helps detect clobbered data.
  char32_t min_cp = 0;
  if ((b0 & 0xE0) == 0xC0) {
    len = 2;
    c = b0 & 0x1F;
    min_cp = 0x80;
  } else if ((b0 & 0xF0) == 0xE0) {
    len = 3;
    c = b0 & 0x0F;
    min_cp = 0x800;
  } else if ((b0 & 0xF8) == 0xF0) {
    len = 4;
    c = b0 & 0x07;
    min_cp = 0x10000;
  } else {
    return std::nullopt;
  }

  if (input.size() < len) return std::nullopt;
  for (std::size_t i = 1; i < len; ++i) {
    const auto bi = static_cast<u8>(input[i]);
    if ((bi & 0xC0) != 0x80) return std::nullopt;
    c = (c << 6) | (bi & 0x3F);
  }
  if (c < min_cp || !is_valid_scalar(c)) return std::nullopt;
  return DecodedCodePoint{c, len};
}

std::size_t encode_utf8(char32_t code_point, std::span<char, 4> out) noexcept {
  if (!is_valid_scalar(code_point)) return 0;
  if (code_point <= 0x7F) {
    out[0] = static_cast<char>(code_point);
    return 1;
  }
  if (code_point <= 0x7FF) {
    out[0] = static_cast<char>(0xC0 | (code_point >> 6));
    out[1] = static_cast<char>(0x80 | (code_point & 0x3F));
    return 2;
  }
  if (code_point <= 0xFFFF) {
    out[0] = static_cast<char>(0xE0 | (code_point >> 12));
    out[1] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    out[2] = static_cast<char>(0x80 | (code_point & 0x3F));
    return 3;
  }
  out[0] = static_cast<char>(0xF0 | (code_point >> 18));
  out[1] = static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
  out[2] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
  out[3] = static_cast<char>(0x80 | (code_point & 0x3F));
  return 4;
}

bool append_utf8(std::string &out, char32_t code_point) {
  std::array<char, 4> buf{};
  const auto len = encode_utf8(code_point, buf);
  if (len == 0) return false;
  out.append(buf.data(), len);
  return true;
}

} // namespace pepp::bts
