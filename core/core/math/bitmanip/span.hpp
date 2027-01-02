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
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>
// A header from many years ago.
// At one point, we had to provide our own span, because some supported platforms did not have a standard library
// implementation. To avoid modifying existing code (e.g., replace bits::span with std::span), we essentially alias bits
// to std::span.
namespace bits {
using ::std::span;

// View a trivially-copyable object, such as a packed header, as its bytes without copying it.
template <typename T> span<const uint8_t> object_bytes(const T &value) noexcept {
  static_assert(std::is_trivially_copyable_v<T>, "Requires trivially copyable types");
  return {reinterpret_cast<const uint8_t *>(&value), sizeof(T)};
}

// View bytes as characters without copying them.
inline std::string_view as_string_view(span<const uint8_t> bytes) {
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}
inline std::string_view as_string_view(span<const char> chars) { return {chars.data(), chars.size()}; }
// View characters as bytes without copying them
inline span<const uint8_t> as_u8_span(std::string_view text) {
  return {reinterpret_cast<const uint8_t *>(text.data()), text.size()};
}

// Return the prefix of str up until (but not including) the first NUL character, or the entire string if there is no
// NUL character.
inline std::string_view until_nul(span<const char> str) {
  const auto text = as_string_view(str);
  return text.substr(0, text.find('\0'));
}
} // namespace bits
