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
#include <array>
#include <cstddef>
#include <fmt/format.h>
#include <optional>
#include <string_view>
#include "core/integers.h"
#include "core/text/ascii.hpp"
#include "core/text/numbers.hpp"

namespace bits {

// The syntax of numeric escape sequences in a string (e.g., \x41).
enum class NumericEscapes : u8 {
  // \xHH takes exactly two digits. \0 is the only octal escape, even before a digit.
  TwoHexDigits,
  // As in GNU as, \x keeps the low byte of all following hex digits, and an octal escape has 1 to 3 digits.
  Gas,
};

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

} // namespace bits
