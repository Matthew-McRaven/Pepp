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
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"
namespace pepp::core::symbol {
class Entry;
/*
 * Some implementation ideas drawn from:
 * Design and Implementation of the Symbol Table for Object-Oriented Programming
 * Language, Yangsun Lee 2017, http://dx.doi.org/10.14257/ijdta.2017.10.7.03
 */

// The symbols of one assembly, indexed by name. A language with nested scopes needs a ScopedMap (ds/scoped_map.hpp).
class LeafTable {
public:
  using entry_ptr_t = std::shared_ptr<symbol::Entry>;
  using map_t = std::unordered_map<bts::StringID, entry_ptr_t, bts::handle_hash<bts::StringID>>;

  explicit LeafTable(u16 pointer_size) noexcept;
  ~LeafTable() noexcept = default;

  LeafTable(const LeafTable &) = delete;
  LeafTable &operator=(const LeafTable &) = delete;
  LeafTable(LeafTable &&) noexcept = delete;
  LeafTable &operator=(LeafTable &&) noexcept = delete;

  // Either returns an existing symbol entry or creates a new, undefined one.
  entry_ptr_t reference(std::string_view name) noexcept;
  // If name not already defined, creates a new, singly-defined symbol entry.
  // Otherwise, modifies the existing symbol to be multiply-defined.
  entry_ptr_t define(std::string_view name) noexcept;
  // Create a symbol for one line's location counter (`.`)
  entry_ptr_t location_counter() noexcept;
  // Unlike reference, will return nullopt if symbol not found.
  std::optional<entry_ptr_t> get(std::string_view name) const noexcept;
  // Returns true if this table contains the matching symbol.
  bool exists(std::string_view name) const noexcept;

  // Return all symbols contained by the table.
  auto entries() const noexcept -> map_t const &;

private:
  u16 _pointer_size;

  // The arena must precede the pool that borrows it.
  bts::ObjectArena _arena;
  bts::HashedStringPool _names{_arena};

  map_t _entries;
  u32 _location_counters = 0;
};

// True if the symbol is a line's location counter, which is internal to the assembler. Their names, <.N>, cannot be
// written in source.
bool is_location_counter(const Entry &entry) noexcept;

// Fill a vector with all symbols within this table excluding location counters.
void enumerate(LeafTable const &table, std::vector<std::shared_ptr<Entry>> &out);

} // namespace pepp::core::symbol
