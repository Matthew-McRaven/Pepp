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
#include <string_view>
#include <vector>
#include "core/formats/elf/packed_access_headers.hpp"

namespace pepp::bts {
// Returns the names of the defined global symbols, as views into the ELF file's string table.
std::vector<std::string_view> defined_globals(const AnyInputElf &elf);
// Like defined_globals, for the undefined symbols.
std::vector<std::string_view> undefined_globals(const AnyInputElf &elf);
} // namespace pepp::bts
