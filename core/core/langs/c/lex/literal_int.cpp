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
#include "core/langs/c/lex/literal_int.hpp"
#include <algorithm>
#include <bit>
#include <optional>
#include <span>
#include <string>
#include "core/langs/c/lex/literal_digits.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/radix.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

std::string_view to_string(IntLiteralError error) noexcept {
  switch (error) {
  case IntLiteralError::NotInteger: return "not an integer constant";
  case IntLiteralError::InvalidDigits: return "invalid digits in integer constant";
  case IntLiteralError::InvalidSuffix: return "invalid integer suffix";
  case IntLiteralError::TooLarge: return "integer constant is too large";
  }
  return {};
}

bool IntLiteral::is_unsigned() const noexcept {
  if (const auto *bit_int = std::get_if<BitIntType>(&type)) return bit_int->is_unsigned;
  return !DataLayout::is_signed(std::get<IntKind>(type));
}

namespace {

// Remove the radix from the start of text
bits::Radix read_radix_prefix(std::string_view &text, bool allow_separators) noexcept {
  struct Prefix {
    char letter;
    bits::Radix radix;
  };
  // Accept 0b (C23) and 0o (C2y) in every standard, as slimcc does.
  constexpr Prefix prefixes[] = {
      {'x', bits::Radix::Hexadecimal}, {'b', bits::Radix::Binary}, {'o', bits::Radix::Octal}};
  for (const auto &[letter, radix] : prefixes) {
    if (take_radix_prefix(text, letter)) return radix;
  }
  // Leave the leading 0 in place so it counts as the first octal digit (e.g., 0'17).
  const bool octal = text.size() >= 2 && text[0] == '0' &&
                     (bits::is_ascii_digit(text[1]) || (allow_separators && text[1] == '\''));
  return octal ? bits::Radix::Octal : bits::Radix::Decimal;
}

// Returns true if the digits contain exponents or a decimal point.
bool has_float_marker(std::string_view text, bits::Radix radix) noexcept {
  const auto exponent = radix == bits::Radix::Hexadecimal ? "pP" : "eE";
  return text.find('.') != std::string_view::npos || text.find_first_of(exponent) != std::string_view::npos;
}

// Consume the digits and C23 separators at the front of the text, and return their value. Returns InvalidDigits if
// there are no digits or a digit outside the radix follows, and TooLarge if the value needs more than 64 bits.
std::expected<u64, IntLiteralError> read_value(std::string_view &text, bits::Radix radix, bool allow_separators) {
  std::string digits;
  const auto count = append_digits(text, radix, allow_separators, digits);
  if (!count || *count == 0 || (!text.empty() && bits::is_ascii_digit(text.front())))
    return std::unexpected(IntLiteralError::InvalidDigits);
  // Every digit lies in the radix, so the conversion fails only on overflow.
  if (const auto value = bits::from_chars_exact<u64>(digits, bits::base_of(radix))) return *value;
  else return std::unexpected(IntLiteralError::TooLarge);
}

struct IntSuffix {
  bool is_unsigned = false;
  // The number of l letters, 0 to 2.
  std::size_t longs = 0;
  bool bit_precise = false;
};

// Consume a u or U from the front of the text. Returns true if there was one.
bool take_unsigned(std::string_view &text) noexcept {
  if (!(text.starts_with('u') || text.starts_with('U'))) return false;
  text.remove_prefix(1);
  return true;
}

// Parse the integer suffix, or return nullopt if it is malformed. C23 6.4.4.1 allows u before or after one of l, ll,
// or wb.
std::optional<IntSuffix> read_suffix(std::string_view text) noexcept {
  IntSuffix suffix;
  suffix.is_unsigned = take_unsigned(text);
  if (text.starts_with("ll") || text.starts_with("LL")) suffix.longs = 2;
  else if (text.starts_with('l') || text.starts_with('L')) suffix.longs = 1;
  else if (text.starts_with("wb") || text.starts_with("WB")) suffix.bit_precise = true;
  text.remove_prefix(suffix.bit_precise ? 2 : suffix.longs);
  if (!suffix.is_unsigned) suffix.is_unsigned = take_unsigned(text);
  if (!text.empty()) return std::nullopt;
  return suffix;
}

// Returns a bit-precise literal of the narrowest width for the value, including a sign bit if signed. A signed _BitInt
// needs at least 2 bits. Returns TooLarge if the width exceeds max_bit_int_width (C23 5.2.4.2.1p1). No extended integer
// type holds the value either, so the constant would have no type (C23 6.4.4.1p7), which C23 forbids (6.4.4p2).
std::expected<IntLiteral, IntLiteralError> bit_precise_literal(u64 value, bool is_unsigned) noexcept {
  const auto magnitude = static_cast<u16>(std::bit_width(value));
  const u16 width = is_unsigned ? std::max<u16>(magnitude, 1) : std::max<u16>(magnitude + 1, 2);
  // The width meets the minimum for its signedness, so any error from make_bit_int is TooWide.
  const auto type = make_bit_int(width, is_unsigned);
  if (!type) return std::unexpected(IntLiteralError::TooLarge);
  else return IntLiteral{value, *type};
}

// Candidate types in the order C23 6.4.4.1 tries them, with C89 also trying unsigned long for decimals.
// A decimal that fits no signed type becomes unsigned long long, as in GCC.
constexpr IntKind unsigned_order[] = {IntKind::UInt, IntKind::ULong, IntKind::ULLong};
constexpr IntKind decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::LLong, IntKind::ULLong};
constexpr IntKind c89_decimal_order[] = {IntKind::Int, IntKind::Long, IntKind::ULong, IntKind::LLong,
                                         IntKind::ULLong};
constexpr IntKind radix_order[] = {IntKind::Int,   IntKind::UInt,  IntKind::Long,
                                   IntKind::ULong, IntKind::LLong, IntKind::ULLong};

// Returns the types to try, in order. Each l in the suffix skips the candidates of the next shorter length.
std::span<const IntKind> candidate_kinds(const IntSuffix &suffix, bits::Radix radix, LangStandard standard) noexcept {
  if (suffix.is_unsigned) return std::span(unsigned_order).subspan(suffix.longs);
  else if (radix != bits::Radix::Decimal) return std::span(radix_order).subspan(suffix.longs * 2);
  else if (standard == LangStandard::C89 && suffix.longs < 2) return std::span(c89_decimal_order).subspan(suffix.longs);
  else return std::span(decimal_order).subspan(suffix.longs);
}

} // namespace

std::expected<IntLiteral, IntLiteralError> parse_int_literal(std::string_view text, const DataLayout &layout,
                                                             const CompileOptions &options) {
  using enum IntLiteralError;
  if (text.empty() || !bits::is_ascii_digit(text.front())) return std::unexpected(NotInteger);
  const bool allow_separators = options.std >= LangStandard::C23;
  const auto radix = read_radix_prefix(text, allow_separators);
  if (has_float_marker(text, radix)) return std::unexpected(NotInteger);

  const auto value = read_value(text, radix, allow_separators);
  if (!value) return std::unexpected(value.error());
  const auto suffix = read_suffix(text);
  if (!suffix) return std::unexpected(InvalidSuffix);
  if (suffix->bit_precise) return bit_precise_literal(*value, suffix->is_unsigned);

  for (const IntKind kind : candidate_kinds(*suffix, radix, options.std)) {
    const u8 bytes = layout.int_spec(kind).size;
    const u64 limit = DataLayout::is_signed(kind) ? bits::max_signed(bytes) : bits::mask(bytes);
    if (*value <= limit) return IntLiteral{*value, kind};
  }
  return std::unexpected(TooLarge);
}

} // namespace pepp::tc::c
