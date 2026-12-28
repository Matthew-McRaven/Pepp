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
#include <string>
#include <string_view>
#include "core/math/bitmanip/radix.hpp"

namespace pepp::tc::c {

// Append the leading digits without separators. Returns their count, or nullopt if a separator is misplaced.
std::optional<std::size_t> append_digits(std::string_view &text, bits::Radix radix, bool allow_separators,
                                         std::string &out);

// Consume a 0 followed by the given letter in either case (e.g., 0x). Returns true if the prefix was present.
bool take_radix_prefix(std::string_view &text, char letter) noexcept;

} // namespace pepp::tc::c
