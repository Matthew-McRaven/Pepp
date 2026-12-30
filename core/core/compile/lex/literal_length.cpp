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
#include "core/compile/lex/literal_length.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::lex {

namespace {

// Returns the length of the element starting the text, or 0 if it is empty, a bare quote, or malformed.
std::size_t element_length(std::string_view text, char quote, bits::NumericEscapes numeric) noexcept {
  if (text.empty() || text[0] == quote) return 0;
  return text[0] == '\\' ? bits::escape_length(text, numeric) : 1;
}

} // namespace

std::size_t char_constant_length(std::string_view text) noexcept {
  // A character constant cannot span lines, unlike a string constant.
  if (text.size() < 3 || text[0] != '\'' || text[1] == '\n' || text[1] == '\r') return 0;
  const auto element = element_length(text.substr(1), '\'', bits::NumericEscapes::TwoHexDigits);
  return element && element + 1 < text.size() && text[element + 1] == '\'' ? element + 2 : 0;
}

std::size_t string_constant_length(std::string_view text, bits::NumericEscapes numeric) noexcept {
  if (text.empty() || text[0] != '"') return 0;
  std::size_t len = 1;
  while (len < text.size()) {
    if (text[len] == '"') return len + 1;
    const auto element = element_length(text.substr(len), '"', numeric);
    if (!element) return 0;
    len += element;
  }
  return 0;
}

} // namespace pepp::tc::lex
