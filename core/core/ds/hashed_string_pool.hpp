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

namespace pepp::bts {

// Zero marks a missing string.
using StringID = pepp::OpaqueHandle<struct HashedStringTag, u32>;

// A pool of strings interned into a borrowed arena.
// Call reset() after resetting or releasing the arena.
class HashedStringPool {
public:
  explicit HashedStringPool(ObjectArena &arena);
  StringID intern(std::string_view text);
  // Return an invalid ID if the text is absent.
  StringID find(std::string_view text) const;
  // Return an empty view for an invalid ID.
  std::string_view text(StringID id) const;
  std::size_t size() const noexcept { return _text.size(); }
  void reset();

private:
  void check_generation() const;

  ObjectArena &_arena;
  ObjectArena::Generation _arena_generation;
  std::unordered_map<std::string_view, StringID> _ids;
  // Position 0 stores ID 1.
  std::vector<std::string_view> _text;
};

} // namespace pepp::bts
