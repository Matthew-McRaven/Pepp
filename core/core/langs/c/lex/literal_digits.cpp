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
#include "core/langs/c/lex/literal_digits.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::c {

std::optional<std::string_view> take_digit_run(std::string_view &text, bits::Radix radix,
                                               bool allow_separators) noexcept {
  const auto is_digit = [base = bits::base_of(radix)](char c) {
    const auto digit = bits::from_hex(c);
    return digit && *digit < base;
  };
  const auto at_separator = [&](std::size_t at) {
    return allow_separators && at > 0 && text[at] == '\'' && at + 1 < text.size() && is_digit(text[at + 1]);
  };
  std::size_t length = 0;
  while (length < text.size() && (is_digit(text[length]) || at_separator(length))) ++length;
  const auto run = text.substr(0, length);
  text.remove_prefix(length);
  if (allow_separators && !text.empty() && text.front() == '\'') return std::nullopt;
  return run;
}

bool take_radix_prefix(std::string_view &text, char letter) noexcept {
  if (text.size() < 2 || text[0] != '0' || (text[1] != letter && text[1] != letter - 'a' + 'A')) return false;
  text.remove_prefix(2);
  return true;
}

} // namespace pepp::tc::c
