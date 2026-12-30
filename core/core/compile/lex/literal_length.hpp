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
#include <string_view>
#include "core/math/bitmanip/radix.hpp"

namespace pepp::tc::lex {

// Returns the length of the character constant starting the text, or 0 if there is none.
std::size_t char_constant_length(std::string_view text) noexcept;
// Returns the length of the string constant starting the text (it may span lines), or 0 if there is none.
std::size_t string_constant_length(std::string_view text,
                                   bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits) noexcept;
} // namespace pepp::tc::lex
