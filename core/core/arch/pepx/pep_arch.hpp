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
#include <optional>
#include <string_view>

namespace pep {
enum class ISA {
  Pep8 = 1,
  Pep9 = 2,
  Pep10 = 3,
};

// Case-insensitive match
std::optional<ISA> isa_from_string(std::string_view str);
// Return canonical, lower-case string format.
std::string_view to_string(ISA isa);
} // namespace pep
