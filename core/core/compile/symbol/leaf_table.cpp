/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/types.hpp"
#include "core/compile/symbol/value.hpp"
#include "fmt/format.h"

pepp::core::symbol::LeafTable::LeafTable(u16 pointer_size) noexcept : _pointer_size(pointer_size) {}

pepp::core::symbol::LeafTable::entry_ptr_t pepp::core::symbol::LeafTable::reference(std::string_view name) noexcept {
  const auto id = _names.intern(name);
  auto &entry = _entries[id];
  if (!entry) entry = std::make_shared<symbol::Entry>(_names.text(id));
  return entry;
}

pepp::core::symbol::LeafTable::entry_ptr_t pepp::core::symbol::LeafTable::define(std::string_view name) noexcept {
  auto entry = reference(name);

  if (entry->is_undefined()) entry->state = DefinitionState::Single;
  else entry->state = DefinitionState::Multiple;
  return entry;
}

pepp::core::symbol::LeafTable::entry_ptr_t pepp::core::symbol::LeafTable::location_counter() noexcept {
  auto entry = define(fmt::format("<.{}>", _location_counters++));
  entry->value = std::make_shared<LocationValue>(0, _pointer_size, 0, Type::LocationCounter);
  entry->visibility = Visibility::Protected;
  return entry;
}

std::optional<pepp::core::symbol::LeafTable::entry_ptr_t>
pepp::core::symbol::LeafTable::get(std::string_view name) const noexcept {
  if (const auto it = _entries.find(_names.find(name)); it != _entries.end()) return it->second;
  return std::nullopt;
}

bool pepp::core::symbol::LeafTable::exists(std::string_view name) const noexcept {
  return _entries.contains(_names.find(name));
}

auto pepp::core::symbol::LeafTable::entries() const noexcept -> const pepp::core::symbol::LeafTable::map_t & {
  return _entries;
}

void pepp::core::symbol::enumerate(const LeafTable &table, std::vector<std::shared_ptr<Entry>> &out) {
  for (const auto &[_, entry] : table.entries())
    if (!is_location_counter(*entry)) out.push_back(entry);
}

bool pepp::core::symbol::is_location_counter(const Entry &entry) noexcept {
  // Not the value's type, since a location counter may alias a label.
  return entry.name.starts_with("<.");
}
