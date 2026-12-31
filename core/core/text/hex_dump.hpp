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
#include <vector>
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace bits {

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

} // namespace bits
