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
#include <span>
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/reserved_ident.hpp"

namespace pepp::tc::c {

IdentTable::IdentTable(bts::ObjectArena &arena) : _arena(arena) { reset(); }

u32 IdentTable::intern(std::string_view text) {
  if (const auto it = _ids.find(text); it != _ids.end()) return it->second;
  // Duplicate text into arena to ensure that we don't cache a temporary.
  const auto copy = _arena.copy_array(std::span<const char>(text.data(), text.size()));
  const std::string_view stored(copy.data(), copy.size());
  const u32 id = static_cast<u32>(_text.size());
  _text.push_back(stored), _ids.emplace(stored, id);
  return id;
}

std::optional<u32> IdentTable::find(std::string_view text) const {
  if (const auto it = _ids.find(text); it != _ids.end()) return it->second;
  return std::nullopt;
}

std::string_view IdentTable::text(u32 id) const { return _text[id]; }

std::optional<u32> IdentTable::keyword_index(u32 id) const noexcept {
  if (id >= _keyword_indices.size() || _keyword_indices[id] == no_keyword) return std::nullopt;
  return _keyword_indices[id];
}

void IdentTable::reset() {
  _ids.clear();
  _text.clear();
  _keyword_indices.clear();
  static_assert(std::size(keywords) < no_keyword, "keyword table indices must fit in a u16");
  for (const auto &entry : reserved_entries) intern(entry.text);
  // Every keyword ID is below the number of reserved identifiers plus keywords.
  _keyword_indices.assign(reserved_entries.size() + std::size(keywords), no_keyword);
  for (std::size_t i = 0; i < std::size(keywords); ++i)
    _keyword_indices[intern(keywords[i].text)] = static_cast<u16>(i);
}

} // namespace pepp::tc::c
