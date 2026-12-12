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

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace pepp::bts {

struct DecodedCodePoint {
  char32_t code_point;
  std::size_t length;
};

// Returns the leading UTF-8 code point, or nullopt if input is truncated, overlong, or a surrogate.
std::optional<DecodedCodePoint> decode_utf8(std::string_view input) noexcept;

// Encodes code_point into out as UTF-8, returning the byte count or 0 for surrogates and out-of-range values.
std::size_t encode_utf8(char32_t code_point, std::span<char, 4> out) noexcept;

// Appends code_point as UTF-8 to out, returning false for surrogates and out-of-range values.
bool append_utf8(std::string &out, char32_t code_point);

// Returns true if code_point can start a Unicode identifier (UAX #31 XID_Start plus C23 math symbols).
bool is_xid_start(char32_t code_point) noexcept;

// Returns true if code_point can continue a Unicode identifier (UAX #31 XID_Continue plus C23 math symbols).
bool is_xid_continue(char32_t code_point) noexcept;

} // namespace pepp::bts
