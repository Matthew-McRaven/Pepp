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

#include "core/ds/unicode/utf16.hpp"
#include "core/ds/unicode/scalar.hpp"

namespace pepp::bts {

std::size_t encode_utf16(char32_t code_point, std::span<char16_t, 2> out) noexcept {
  if (!is_valid_scalar(code_point)) return 0;
  else if (code_point <= 0xFFFF) {
    out[0] = static_cast<char16_t>(code_point);
    return 1;
  } else { // Unicode Standard, Section 3.9.2, Table 3-5.
    const auto offset = code_point - 0x10000;
    out[0] = static_cast<char16_t>(0xD800 + (offset >> 10));
    out[1] = static_cast<char16_t>(0xDC00 + (offset & 0x3FF));
    return 2;
  }
}

} // namespace pepp::bts
