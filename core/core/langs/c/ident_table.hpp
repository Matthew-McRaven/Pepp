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

// A string pool to hold the parsed identifiers of source programs. Pre-populated from ReservedIdentifiers.
// Prefer this over StringPool in compiler to avoidO(lgn) insertion. Must not outlive the current generation of the
// arena.
class IdentTable {
public:
  explicit IdentTable(bts::ObjectArena &arena);
  // Return the key of the identifier for a given piece of text, creating an entry if it does not exist.
  u32 intern(std::string_view text);
  // Returns the ID of an interned identifier, if any.
  std::optional<u32> find(std::string_view text) const;
  // Text for a given identifier, if it exists. Otherwise empty.
  std::string_view text(u32 id) const;
  // If the identifier is a keyword
  // Returns the index of an ID in the keyword table, or nullopt if the ID is not a keyword.
  std::optional<u32> keyword_index(u32 id) const noexcept;
  std::size_t size() const noexcept { return _text.size(); }
  // Clear the table and re-insert reserved keywords.
  void reset();

private:
  static constexpr u16 no_keyword = 0xFFFF;

  bts::ObjectArena &_arena;
  std::unordered_map<std::string_view, u32> _ids;
  // Indexed by ID.
  std::vector<std::string_view> _text;
  // Indexed by ID. Each entry is a keyword table index, or no_keyword for a non-keyword. IDs past the end are not
  // keywords.
  std::vector<u16> _keyword_indices;
};

} // namespace pepp::tc::c
