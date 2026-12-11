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
#include "core/langs/c/lex/int_literal.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <span>
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/radix.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

bool IntLiteral::is_unsigned() const noexcept {
  if (const auto *bit_int = std::get_if<BitIntType>(&type)) return bit_int->is_unsigned;
  return !DataLayout::is_signed(std::get<IntKind>(type));
}

std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options) noexcept {
  using enum IntLiteralError;
  if (text.empty() || !bits::is_ascii_digit(text.front())) return std::unexpected(NotInteger);
  const bool allow_separators = options.std >= CStd::C23;
  const auto has_prefix = [&](char letter) {
    return text.size() >= 2 && text[0] == '0' && (text[1] == letter || text[1] == letter - 'a' + 'A');
  };

  // Accept 0b (C23) and 0o (C2y) in every standard, as slimcc does.
  auto radix = bits::Radix::Decimal;
  if (has_prefix('x')) radix = bits::Radix::Hexadecimal;
  else if (has_prefix('b')) radix = bits::Radix::Binary;
  else if (has_prefix('o')) radix = bits::Radix::Octal;
  if (radix != bits::Radix::Decimal) {
    text.remove_prefix(2);
  } else if (text.size() >= 2 && text[0] == '0' &&
             (bits::is_ascii_digit(text[1]) || (allow_separators && text[1] == '\''))) {
    // Leave the leading 0 in place so it counts as the first octal digit (e.g., 0'17).
    radix = bits::Radix::Octal;
  }

  const bool hex = radix == bits::Radix::Hexadecimal;
  const auto base = bits::base_of(radix);
  if (text.find('.') != std::string_view::npos ||
      text.find_first_of(hex ? "pP" : "eE") != std::string_view::npos)
    return std::unexpected(NotInteger);

  u64 value = 0;
  bool has_digits = false;
  bool after_separator = false;
  while (!text.empty()) {
    if (allow_separators && text.front() == '\'') {
      if (!has_digits || after_separator) return std::unexpected(InvalidDigits);
      after_separator = true;
      text.remove_prefix(1);
      continue;
    }
    const auto digit = bits::from_hex(text.front());
    if (!digit || *digit >= base) break;
    if (value > (std::numeric_limits<u64>::max() - *digit) / base) return std::unexpected(TooLarge);
    value = value * base + *digit;
    has_digits = true;
    after_separator = false;
    text.remove_prefix(1);
  }
  if (!has_digits || after_separator || (!text.empty() && bits::is_ascii_digit(text.front())))
    return std::unexpected(InvalidDigits);

  // C23 6.4.4.1 allows u before or after one of l, ll, or wb.
  bool is_unsigned = false;
  std::size_t longs = 0;
  bool bit_precise = false;
  const auto take_unsigned = [&] {
    if (is_unsigned || !(text.starts_with('u') || text.starts_with('U'))) return;
    is_unsigned = true;
    text.remove_prefix(1);
  };
  take_unsigned();
  if (text.starts_with("ll") || text.starts_with("LL")) longs = 2;
  else if (text.starts_with('l') || text.starts_with('L')) longs = 1;
  else if (text.starts_with("wb") || text.starts_with("WB")) bit_precise = true;
  text.remove_prefix(bit_precise ? 2 : longs);
  take_unsigned();
  if (!text.empty()) return std::unexpected(InvalidSuffix);

  if (bit_precise) {
    // Use the narrowest width that holds the value, plus a sign bit for wb. A signed _BitInt needs at least 2 bits.
    const auto magnitude = static_cast<u16>(std::bit_width(value));
    const u16 width = is_unsigned ? std::max<u16>(magnitude, 1) : std::max<u16>(magnitude + 1, 2);
    return IntLiteral{value, BitIntType{width, is_unsigned}};
  }

  // Order candidates per C23 6.4.4.1, with C89 also trying unsigned long for decimals.
  // If no signed type fits a decimal, slimcc and GCC fall back to unsigned long long.
  constexpr IntKind unsigned_order[] = {IntKind::UInt, IntKind::ULong, IntKind::ULLong};
  constexpr IntKind decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::LLong, IntKind::ULLong};
  constexpr IntKind c89_decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::ULong, IntKind::LLong,
                                           IntKind::ULLong};
  constexpr IntKind radix_order[] = {IntKind::Int,   IntKind::UInt,  IntKind::Long,
                                     IntKind::ULong, IntKind::LLong, IntKind::ULLong};

  std::span<const IntKind> candidates;
  if (is_unsigned) candidates = std::span(unsigned_order).subspan(longs);
  else if (radix != bits::Radix::Decimal) candidates = std::span(radix_order).subspan(longs * 2);
  else if (options.std == CStd::C89 && longs < 2) candidates = std::span(c89_decimal_order).subspan(longs);
  else candidates = std::span(decimal_order).subspan(longs);

  for (IntKind kind : candidates) {
    const u8 bytes = layout.int_spec(kind).size;
    const u64 limit = DataLayout::is_signed(kind) ? bits::max_signed(bytes) : bits::mask(bytes);
    if (value <= limit) return IntLiteral{value, kind};
  }
  return std::unexpected(TooLarge);
}

} // namespace pepp::tc::c
