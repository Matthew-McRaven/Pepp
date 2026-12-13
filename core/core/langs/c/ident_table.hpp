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
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

// Zero marks a missing identifier.
using IdentID = pepp::OpaqueHandle<struct IdentTag, u32>;

// A pool of identifiers seeded with the preprocessor's reserved names.
// Reset the table before using it after an arena reset.
class IdentTable {
public:
  explicit IdentTable(bts::ObjectArena &arena);
  // Return the key of the identifier for a given piece of text, creating an entry if it does not exist.
  IdentID intern(std::string_view text);
  // Return an invalid ID if the text is absent.
  IdentID find(std::string_view text) const;
  // Text for a given identifier, if it exists. Otherwise empty.
  std::string_view text(IdentID id) const;
  std::size_t size() const noexcept { return _text.size(); }
  // Clear the table and re-insert the preprocessor's reserved identifiers.
  void reset();

private:
  bts::ObjectArena &_arena;
  bts::ObjectArena::Generation _arena_generation;
  std::unordered_map<std::string_view, IdentID> _ids;
  // Position 0 stores ID 1.
  std::vector<std::string_view> _text;
};

} // namespace pepp::tc::c
