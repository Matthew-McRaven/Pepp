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
#include "core/langs/c/lex/constant_digits.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

std::optional<std::size_t> append_digits(std::string_view &text, bits::Radix radix, bool allow_separators,
                                         std::string &out) {
  const auto move_group = [&] {
    const auto length = bits::digits_length(text, radix);
    out += text.substr(0, length);
    text.remove_prefix(length);
    return length;
  };
  std::size_t count = move_group();
  while (allow_separators && text.starts_with('\'')) {
    text.remove_prefix(1);
    const auto length = move_group();
    if (count == 0 || length == 0) return std::nullopt;
    count += length;
  }
  return count;
}

bool take_radix_prefix(std::string_view &text, char letter) noexcept {
  if (text.size() < 2 || text[0] != '0' || (text[1] != letter && text[1] != letter - 'a' + 'A')) return false;
  text.remove_prefix(2);
  return true;
}

} // namespace pepp::tc::c
