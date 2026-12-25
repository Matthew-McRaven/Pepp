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

#include <unordered_map>
#include <vector>
#include "core/compile/source/source_table.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

struct PresumedLocation {
  support::SourceFileID file;
  u32 line;
};

// The #line directives of each file, which renumber later lines and rename the file. A file read twice shares its
// directives.
// TODO: Key the directives by inclusion, as Clang's FileID does. A macro-dependent #line in a header read twice leaves
// a stale entry from the first inclusion, which skews the lines reported for the second.
class LineTable {
public:
  void clear();
  // Record a #line directive. Later lines shift by a delta and report a new file, or the previous directive's file if
  // none is given.
  void add(support::SourceFileID file, u32 first_line, i64 delta, support::SourceFileID presumed_file);
  // Apply the latest #line directive at or before the physical line.
  PresumedLocation presumed_location(support::SourceFileID file, u32 line) const;

private:
  struct Entry {
    u32 first_line;
    i64 delta;
    support::SourceFileID presumed_file;
  };
  // Returns the last directive starting at or before a line, or null if there is none.
  const Entry *find(support::SourceFileID file, u32 line) const;

  // Directives of each file sorted by first_line, keyed by file ID.
  std::unordered_map<support::SourceFileID, std::vector<Entry>, pepp::handle_hash<support::SourceFileID>> _entries;
};

} // namespace pepp::tc::c
