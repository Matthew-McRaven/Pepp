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
 */
#pragma once
#include <charconv>
#include <concepts>
#include <cstddef>
#include <expected>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>
#include "core/integers.h"
#include "core/text/ascii.hpp"

namespace bits {

// The base in which an integer is written.
enum class Radix : u8 { Binary, Octal, Decimal, Hexadecimal };

// Returns the numeric base of radix (e.g., 16 for Hexadecimal).
constexpr int base_of(Radix radix) noexcept {
  switch (radix) {
  case Radix::Binary: return 2;
  case Radix::Octal: return 8;
  case Radix::Decimal: return 10;
  case Radix::Hexadecimal: return 16;
  }
  return 10;
}

// Returns the number of leading characters of the text that are digits in the radix.
constexpr std::size_t digits_length(std::string_view text, Radix radix) noexcept {
  std::size_t len = 0;
  for (; len < text.size(); ++len)
    if (const auto digit = from_hex(text[len]); !digit || *digit >= base_of(radix)) break;
  return len;
}

// Returns the length of the C integer starting the text, which is decimal digits or 0x and hexadecimal digits. A 0x
// without digits counts as 2, so the caller can reject it. Returns 0 if the text does not start with a digit.
constexpr std::size_t c_integer_length(std::string_view text) noexcept {
  if (text.starts_with("0x") || text.starts_with("0X")) return 2 + digits_length(text.substr(2), Radix::Hexadecimal);
  return digits_length(text, Radix::Decimal);
}

// If parsing text as an integer of the specified base does not consume every character, return nullopt. Otherwise the
// value as T.
template <std::integral T> std::optional<T> from_chars_exact(std::string_view text, int base = 10) {
  T value{};
  const auto *end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value, base);
  if (text.empty() || ec != std::errc{} || ptr != end) return std::nullopt;
  return value;
}

// Reads the whole text as a float in the classic locale, unlike std::strtof and std::strtod. Returns invalid_argument
// for empty text, leading whitespace or leftover text, and result_out_of_range for an overflow. It returns a subnormal
// or zero on underflow. libc++ also reads hexadecimal text (e.g., 0x1.8p1), which the C lexer relies on.
template <std::floating_point T> std::expected<T, std::errc> from_chars_exact(std::string_view text);

// Parses digits in a base. Returns the maximum u64 on overflow, or 0 if the text is not digits.
inline u64 saturating_u64(std::string_view digits, int base) noexcept {
  u64 value = 0;
  if (std::from_chars(digits.data(), digits.data() + digits.size(), value, base).ec == std::errc::result_out_of_range)
    return std::numeric_limits<u64>::max();
  return value;
}

// An integer literal in a radix.
struct ParsedInteger {
  u64 value = 0;
  Radix radix = Radix::Decimal;
  bool operator==(const ParsedInteger &) const = default;
};
// Parse an integer literal as recognized by C/C++ (e.g., 10, 0x1F), or nullopt if parsing does not consume the whole
// string.
std::optional<ParsedInteger> c_integer(std::string_view word);
// As above, but under GNU ld's rules for integers (e.g., 0x1F, $1F, 1Fh, 101b, 17o, 010, 4K) or nullopt.
// Leading 0s are octal, unless followed by a x. Suffixes b/o/h force a specific base. k/m multiply by 1024 to the
// 1/2 power respectively.
std::optional<ParsedInteger> ld_integer(std::string_view word);

} // namespace bits
