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

#include <vector>
#include "core/compile/source/source_table.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

// Index of a macro expansion in an ExpansionTable. Zero means no expansion produced the token.
struct ExpansionID {
  u32 value = 0;
  constexpr bool valid() const noexcept { return value != 0; }
  auto operator<=>(const ExpansionID &) const = default;
  bool operator==(const ExpansionID &) const = default;
};

// A macro call, kept so diagnostics can trace a token back through its parent calls.
struct Expansion {
  support::SourceLocation call_site;
  // The physical line of the call token.
  u32 line = 0;
  // The expansion producing the call, or invalid if written in source.
  ExpansionID parent;
  // The IdentTable ID of the macro name.
  u32 macro_name = 0;
};

// The macro expansions kept after their tokens are freed, until clear().
class ExpansionTable {
public:
  ExpansionTable();
  ExpansionID add(const Expansion &expansion);
  const Expansion &at(ExpansionID id) const;
  // Returns the outermost call in the chain containing an expansion, or the expansion itself if it has no parent.
  ExpansionID root(ExpansionID id) const;
  void clear();

private:
  // Indexed by ID. Index 0 is unused.
  std::vector<Expansion> _entries;
};

} // namespace pepp::tc::c
