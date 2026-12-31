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

namespace pepp::tc::support {

// Track the directives of each file that set the location reported for later lines (e.g., #line, .loc).
// Re-reading a file will share its directives.
// TODO: Key the directives by inclusion, as Clang's FileID does. A macro-dependent #line in a header read twice leaves
// a stale entry from the first inclusion, which skews the lines reported for the second.
class LineDirectives {
public:
  struct Entry {
    // The first physical line covered by the directive.
    u32 first_line;
    // The location reported for first_line. An invalid file means the physical file.
    PresumedLocation location;
  };

  void clear();
  // Record a directive. An invalid file inherits the file of the preceding line's directive.
  void add(SourceFileID file, u32 first_line, PresumedLocation location);
  bool contains(SourceFileID file) const { return _entries.contains(file); }
  // Returns the last directive starting at or before a physical line, or null. add() and clear() invalidate it.
  const Entry *find(SourceFileID file, u32 line) const;
  // Returns a line's location, counting lines from the last directive (like #line).
  PresumedLocation presumed_location(SourceFileID file, u32 line) const;

private:
  // Directives of each file sorted by first_line, keyed by file ID.
  std::unordered_map<SourceFileID, std::vector<Entry>, bts::handle_hash<SourceFileID>> _entries;
};

} // namespace pepp::tc::support
