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
#include <string_view>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

// An ELF string table under construction, in which a tail reuses the bytes of a longer name.
class StringTableBuilder {
public:
  // Returns the index of the name up to its first null, or 0 if it is empty. The text must outlive the builder.
  u32 add(std::string_view name);
  // Returns the bytes of the table, which depend only on the set of names.
  std::vector<char> finalize();
  // Must follow finalize().
  u32 offset(u32 index) const;

private:
  // ELF requires the empty name at offset 0.
  std::vector<std::string_view> _names{std::string_view{}};
  std::vector<u32> _offsets;
};

} // namespace pepp::bts
