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
#include <string>
#include "core/formats/dwarf/enums.hpp"

namespace pepp::bts {
// Return the text printed by GNU readelf.
std::string to_string(Tags value);
std::string to_string(AttributeNames value);
std::string to_string(AttributeForms value);
std::string to_string(UnitTypes value);
std::string to_string(Languages value);
std::string to_string(BaseTypeEncodings value);
std::string to_string(Operations value);
std::string to_string(CallFrameOpcodes value);
} // namespace pepp::bts
