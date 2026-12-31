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
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include "core/integers.h"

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

} // namespace bits
