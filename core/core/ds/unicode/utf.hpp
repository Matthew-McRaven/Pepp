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
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include "core/integers.h"

namespace pepp::bts {

struct DecodedCodePoint {
  char32_t code_point;
  std::size_t length;
};

// The code units of one character, at most four in UTF-8 and two in UTF-16.
struct CodeUnits {
  std::array<u32, 4> units{};
  u8 count = 0;

  std::span<const u32> view() const noexcept { return std::span(units).first(count); }
};

// Returns true for a code point outside the surrogates and at most U+10FFFF.
constexpr bool is_valid_scalar(char32_t code_point) noexcept {
  return code_point <= 0x10FFFF && (code_point < 0xD800 || code_point > 0xDFFF);
}

// Returns true for the second and later bytes of a UTF-8 sequence.
constexpr bool is_continuation_byte(char byte) noexcept { return (byte & 0xC0) == 0x80; }

// Returns the code point starting the text, or nullopt if its sequence is truncated, overlong, or not a valid scalar.
std::optional<DecodedCodePoint> decode_utf8(std::string_view text) noexcept;

// The encoders throw std::logic_error unless the code point is a valid scalar.
CodeUnits encode_utf8(char32_t code_point);
CodeUnits encode_utf16(char32_t code_point);
void append_utf8(std::string &out, char32_t code_point);

} // namespace pepp::bts
