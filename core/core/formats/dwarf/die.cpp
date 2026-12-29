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

#include "core/formats/dwarf/die.hpp"
#include <algorithm>

const pepp::bts::DebugInfoAttribute *pepp::bts::DebugInfoEntry::find_attribute(AttributeNames name) const {
  const auto it = std::ranges::find(attributes, name, &DebugInfoAttribute::name);
  return it == attributes.end() ? nullptr : &*it;
}

const pepp::bts::FormValue *pepp::bts::DebugInfoEntry::find(AttributeNames name) const {
  const auto *attribute = find_attribute(name);
  return attribute ? &attribute->value : nullptr;
}
