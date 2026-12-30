/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <concepts>
#include <expected>
#include <iostream>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include "../../integers.h"
#include "core/math/bitmanip/radix.hpp"
#include "core/math/bitmanip/span.hpp"
#include "fmt/format.h"

namespace bits {

constexpr bool is_ascii_alpha(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
// Returns true if c is a space, \t, \n, \v, \f, or \r.
constexpr bool is_ascii_space(char c) noexcept { return c == ' ' || (c >= '\t' && c <= '\r'); }
constexpr bool is_ascii_digit(char c) noexcept { return c >= '0' && c <= '9'; }
// Returns true if c is a printing character. A space is one.
constexpr bool is_ascii_print(char c) noexcept { return c >= 0x20 && c < 0x7F; }
constexpr bool is_ascii_ident(char c) noexcept { return is_ascii_alpha(c) || is_ascii_digit(c) || c == '_'; }
constexpr bool is_ascii_xdigit(char c) noexcept {
  return is_ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Returns the numeric value (0..15) of a hex digit, or nullopt if c is not hexadecimal.
constexpr std::optional<u8> from_hex(char c) noexcept {
  if (c >= '0' && c <= '9') return static_cast<u8>(c - '0');
  if (c >= 'a' && c <= 'f') return static_cast<u8>(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return static_cast<u8>(c - 'A' + 10);
  return std::nullopt;
}

// A backslash escape that is one letter (e.g., \n), as opposed to \xHH.
struct SimpleEscape {
  char letter;
  u8 value;
};
inline constexpr std::array<SimpleEscape, 10> simple_escapes = {{
    {'\\', '\\'},
    {'\'', '\''},
    {'"', '"'},
    {'b', '\b'},
    {'f', '\f'},
    {'n', '\n'},
    {'r', '\r'},
    {'t', '\t'},
    {'v', '\v'},
    {'0', '\0'},
}};

// Returns the byte value of the escaped character, or nullopt if not a valid single-character escape.
// The backslash must not be included.
constexpr std::optional<u8> simple_escape_value(char letter) noexcept {
  for (const auto &escape : simple_escapes)
    if (escape.letter == letter) return escape.value;
  return std::nullopt;
}

// Returns the number of leading characters of the text that are digits in the radix.
constexpr std::size_t digits_length(std::string_view text, Radix radix) noexcept {
  std::size_t len = 0;
  for (; len < text.size(); ++len)
    if (const auto digit = from_hex(text[len]); !digit || *digit >= base_of(radix)) break;
  return len;
}

constexpr bool is_hex_escape(std::string_view text) noexcept { return text[1] == 'x' || text[1] == 'X'; }

// Returns the length of the GNU as escape starting the text, or 0. The text must hold '\' and another character.
constexpr std::size_t gas_escape_length(std::string_view text) noexcept {
  if (is_hex_escape(text)) {
    const auto digits = digits_length(text.substr(2), Radix::Hexadecimal);
    return digits ? 2 + digits : 0;
  }
  const auto digits = digits_length(text.substr(1, 3), Radix::Octal);
  if (!digits) return simple_escape_value(text[1]) ? 2 : 0;
  // GNU as and LLVM read \18 and \400 differently, so reject both.
  const bool digit_follows = digits < 3 && 1 + digits < text.size() && is_ascii_digit(text[1 + digits]);
  return digit_follows || (digits == 3 && text[1] > '3') ? 0 : 1 + digits;
}

// Returns the length of the escape sequence starting the text, backslash included, or 0 if it is invalid.
constexpr std::size_t escape_length(std::string_view text,
                                    NumericEscapes numeric = NumericEscapes::TwoHexDigits) noexcept {
  if (text.size() < 2 || text[0] != '\\') return 0;
  else if (numeric == NumericEscapes::Gas) return gas_escape_length(text);
  else if (simple_escape_value(text[1])) return 2;
  if (is_hex_escape(text) && text.size() >= 4 && is_ascii_xdigit(text[2]) && is_ascii_xdigit(text[3])) return 4;
  return 0;
}

// Returns the length of the C integer starting the text, which is decimal digits or 0x and hexadecimal digits. A 0x
// without digits counts as 2, so the caller can reject it. Returns 0 if the text does not start with a digit.
constexpr std::size_t c_integer_length(std::string_view text) noexcept {
  if (text.starts_with("0x") || text.starts_with("0X")) return 2 + digits_length(text.substr(2), Radix::Hexadecimal);
  return digits_length(text, Radix::Decimal);
}

template <typename Iterator> bool characters_to_byte(Iterator &start, Iterator end, u8 &value) {
  // If start == end, then there are no characters to parse!
  if (start == end) {
    return false;
  }
  char head = *start++;
  if (head == '\\') {
    if (start == end) return false;
    head = *start++;
    if (const auto simple = simple_escape_value(head)) {
      value = *simple;
    } else if (head == 'x' || head == 'X') { // hex strings!
      // Exactly two hex digits
      if (end - start < 2) return false;
      const auto hi = from_hex(*start++), lo = from_hex(*start++);
      if (!hi || !lo) return false;
      value = static_cast<u8>(*hi * 16 + *lo);
    } else return false; // Unknown escape sequence.
  } else {
    value = head;
  }
  return true;
}

// The byte denoted by text, which must be exactly one character or escape sequence, e.g. the text between the quotes of
// a character constant.
inline std::optional<u8> escaped_to_byte(std::string_view text) {
  auto start = text.begin(), end = text.end();
  u8 value = 0;
  if (!characters_to_byte(start, end, value) || start != end) return std::nullopt;
  return value;
}

template <typename OutputIt> OutputIt byte_to_escaped(u8 value, OutputIt out) {
  // Quotes print raw, since only the caller knows which quote delimits the literal.
  for (const auto &escape : simple_escapes)
    if (escape.value == value && escape.letter != '\'' && escape.letter != '"')
      return *out++ = '\\', *out++ = escape.letter, out;
  if (is_ascii_print(static_cast<char>(value))) return *out++ = static_cast<char>(value), out;
  else return fmt::format_to(out, "\\x{:02X}", value);
}

// Returns the byte denoted by a GNU as escape. Callers must delimit it with escape_length().
constexpr u8 gas_escape_value(std::string_view escape) noexcept {
  const bool is_hex = is_hex_escape(escape);
  if (!is_hex && !is_ascii_digit(escape[1])) return simple_escape_value(escape[1]).value_or(0);
  u8 ret = 0;
  for (const char digit : escape.substr(is_hex ? 2 : 1))
    ret = static_cast<u8>(ret * (is_hex ? 16 : 8) + from_hex(digit).value_or(0));
  return ret;
}

// Like byte_to_escaped(), but in the syntax of GNU as.
template <typename OutputIt> OutputIt byte_to_gas_escaped(u8 value, OutputIt out) {
  if (is_ascii_print(static_cast<char>(value)) && value != '\\') return *out++ = static_cast<char>(value), out;
  // Print \v and 0 in octal, since LLVM rejects \v and GNU as reads a digit after \0 as part of the escape.
  for (const auto &escape : simple_escapes)
    if (escape.value == value && value != '\v' && value != 0) return *out++ = '\\', *out++ = escape.letter, out;
  return fmt::format_to(out, "\\{:03o}", value);
}

struct SeparatorRule {
  bool skipFirst;
  char separator;
  // A rule with modulus 0 never applies.
  u16 modulus;
};

// Writes each byte as two uppercase hex digits, inserting separators at the appropriate times.
size_t bytes_to_ascii_hex(span<char> out, span<const u8> in, bits::span<const SeparatorRule> separator);
// Copy printable ASCII characters from in to out, inserting separators at the appropriate times.
// Non-printable characters are replaced by a "." / full-stop.
size_t bytes_to_printable_ascii(span<char> out, span<const u8> in, bits::span<const SeparatorRule> separator);
// Returns one byte per pair of hex digits. Skips spaces, \t, \n and \r around pairs. Returns nullopt for other text.
std::optional<std::vector<u8>> ascii_hex_to_byte(span<const char> in);

inline void to_upper_inplace(std::string &s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
}

inline std::string to_upper(const std::string &s) {
  std::string s_copy = s;
  to_upper_inplace(s_copy);
  return s_copy;
}

inline std::string to_upper(std::string_view s) {
  std::string s_copy{s};
  to_upper_inplace(s_copy);
  return s_copy;
}

inline void to_lower_inplace(std::string &s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
}

inline std::string to_lower(const std::string &s) {
  std::string s_copy = s;
  to_lower_inplace(s_copy);
  return s_copy;
}
inline std::string to_lower(std::string_view s) {
  std::string s_copy{s};
  to_lower_inplace(s_copy);
  return s_copy;
}

inline std::string_view chopped(std::string_view sv, std::size_t n) {
  if (n >= sv.size()) return {};
  return sv.substr(0, sv.size() - n);
}

inline bool contains(std::string_view haystack, std::string_view needle) {
  return haystack.find(needle) != std::string_view::npos;
}

// Return the prefix of str up until (but not including) the first NUL character, or the entire string if there is no
// NUL character.
inline std::string_view until_nul(span<const char> str) {
  return std::string_view(str.data(), std::find(str.begin(), str.end(), '\0') - str.begin());
}

// Strip trailing ASCII whitespace.
inline std::string_view rtrimmed_view(std::string_view str) {
  std::size_t size = str.size();
  while (size > 0 && is_ascii_space(str[size - 1])) size--;
  return str.substr(0, size);
}

// Strip leading and trailing ASCII whitespace.
inline std::string_view trimmed_view(std::string_view str) {
  std::size_t start = 0;
  while (start < str.size() && is_ascii_space(str[start])) ++start;
  return rtrimmed_view(str.substr(start));
}

inline std::string rtrimmed(const std::string &str) { return std::string{rtrimmed_view(str)}; }

// Right-strip every trailing byte matching c.
inline std::string_view rtrimmed_view(std::string_view str, char c) {
  while (!str.empty() && str.back() == c) str.remove_suffix(1);
  return str;
}

// View bytes as characters without copying them.
inline std::string_view as_string_view(span<const u8> bytes) {
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}
inline std::string_view as_string_view(span<const char> chars) { return {chars.data(), chars.size()}; }
// View characters as bytes without copying them
inline span<const u8> as_u8_span(std::string_view text) {
  return {reinterpret_cast<const u8 *>(text.data()), text.size()};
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
template <std::floating_point T> std::expected<T, std::errc> from_chars_exact(std::string_view text) {
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  T value{};
  in >> std::noskipws >> value;
  if (text.empty() || !in.eof()) return std::unexpected(std::errc::invalid_argument);
  // libc++ stores infinity on overflow and libstdc++ stores the maximum, so compare the magnitude. libc++ also sets
  // failbit on underflow, which is a valid result.
  else if (in.fail() && std::fabs(value) >= std::numeric_limits<T>::max())
    return std::unexpected(std::errc::result_out_of_range);
  return value;
}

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
