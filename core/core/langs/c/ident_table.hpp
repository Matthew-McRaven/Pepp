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
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/ds/alloc/object_arena.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

// Maps identifiers to dense IDs, copying each into an arena that must outlive the table.
class IdentTable {
public:
  explicit IdentTable(bts::ObjectArena &arena);
  // Returns the ID of the spelling, adding it if it is new.
  u32 intern(std::string_view ident);
  // Returns the ID of an interned spelling, if any.
  std::optional<u32> find(std::string_view ident) const;
  // Returns the spelling interned under an ID. The view is valid until the arena resets.
  std::string_view spelling(u32 id) const;
  // Returns the position of an ID's spelling in keywords, or nullopt if the spelling is not a keyword.
  std::optional<u32> keyword_index(u32 id) const noexcept;
  std::size_t size() const noexcept { return _text.size(); }
  // Clear the table, then intern the reserved identifiers and the keywords. Must be called after the arena resets.
  void reset();

private:
  static constexpr u16 no_keyword = 0xFFFF;

  bts::ObjectArena &_arena;
  std::unordered_map<std::string_view, u32> _ids;
  // The spelling of each ID, indexed by ID.
  std::vector<std::string_view> _text;
  // Indexed by ID, holding a position in keywords or no_keyword. IDs past the end are not keywords.
  std::vector<u16> _keyword_indices;
};


} // namespace pepp::tc::c
