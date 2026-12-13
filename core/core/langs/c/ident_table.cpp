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
#include "core/langs/c/lex/keywords.hpp"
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

const KeywordEntry *IdentTable::keyword(IdentID id) const noexcept {
  assert(_arena_generation == _arena.generation());
  if (!id || id.value > _keyword_indices.size()) return nullptr;
  const auto index = _keyword_indices[id.value - 1];
  return index == no_keyword ? nullptr : &keywords[index];
}

void IdentTable::reset() {
  _ids.clear();
  _text.clear();
  _keyword_indices.clear();
  _arena_generation = _arena.generation();
  static_assert(std::size(keywords) < no_keyword, "keyword table indices must fit in a u16");
  for (const auto &entry : reserved_entries) intern(entry.text);
  _keyword_indices.assign(reserved_entries.size() + std::size(keywords), no_keyword);
  for (std::size_t i = 0; i < std::size(keywords); ++i)
    _keyword_indices[intern(keywords[i].text).value - 1] = static_cast<u16>(i);
}

} // namespace pepp::tc::c
