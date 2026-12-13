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
#include "core/langs/c/expansion_table.hpp"
#include <stdexcept>

namespace pepp::tc::c {

ExpansionTable::ExpansionTable() : _entries(1) {}

ExpansionID ExpansionTable::add(const Expansion &expansion) {
  _entries.push_back(expansion);
  return ExpansionID{static_cast<u32>(_entries.size() - 1)};
}

const Expansion &ExpansionTable::at(ExpansionID id) const {
  if (!id || id.value >= _entries.size()) throw std::out_of_range("Invalid macro expansion ID");
  return _entries[id.value];
}

ExpansionID ExpansionTable::root(ExpansionID id) const {
  while (const auto parent = std::visit([](const auto &expansion) { return expansion.parent; }, at(id))) id = parent;
  return id;
}

void ExpansionTable::clear() { _entries.resize(1); }

} // namespace pepp::tc::c
