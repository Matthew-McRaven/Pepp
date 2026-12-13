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

#include "core/langs/c/ident_table.hpp"
#include <cassert>
#include <span>
#include "core/langs/c/reserved_ident.hpp"

namespace pepp::tc::c {

IdentTable::IdentTable(bts::ObjectArena &arena) : _arena(arena) { reset(); }

IdentID IdentTable::intern(std::string_view text) {
  if (const auto id = find(text)) return id;
  // Duplicate text into arena to ensure that we don't cache a temporary.
  const auto copy = _arena.copy_array(std::span<const char>(text.data(), text.size()));
  const std::string_view stored(copy.data(), copy.size());
  const IdentID id{static_cast<u32>(_text.size() + 1)};
  _text.push_back(stored), _ids.emplace(stored, id);
  return id;
}

IdentID IdentTable::find(std::string_view text) const {
  assert(_arena_generation == _arena.generation());
  if (const auto it = _ids.find(text); it != _ids.end()) return it->second;
  return {};
}

std::string_view IdentTable::text(IdentID id) const {
  assert(_arena_generation == _arena.generation());
  return id && id.value <= _text.size() ? _text[id.value - 1] : std::string_view{};
}

void IdentTable::reset() {
  _ids.clear();
  _text.clear();
  _arena_generation = _arena.generation();
  for (const auto &entry : reserved_entries) intern(entry.text);
}

} // namespace pepp::tc::c
