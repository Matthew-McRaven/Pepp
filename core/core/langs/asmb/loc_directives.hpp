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
#include <map>
#include <unordered_map>
#include "core/compile/source/source_table.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::asmb {
class Context;

// The effect of the .file and .loc directives read so far.
class LocDirectives {
public:
  // Returns false if the number already belongs to a different file.
  bool add_file(u32 number, support::SourceFileID file);
  // Returns a falsey ID if no .file directive assigned the number.
  support::SourceFileID file(u32 number) const;
  // Set the location of the lines from the first line up to the next .loc.
  void add_loc(support::SourceFileID source, u32 first_line, support::PresumedLocation location);
  bool has_loc(support::SourceFileID source) const { return _locations.contains(source); }
  // Returns the location assigned to a line, or {} before the first .loc.
  support::PresumedLocation find(support::SourceFileID source, u32 line) const;

private:
  std::unordered_map<u32, support::SourceFileID> _files;
  // Each .loc's location, keyed by its source file and then by the first line it covers.
  std::unordered_map<support::SourceFileID, std::map<u32, support::PresumedLocation>,
                     bts::handle_hash<support::SourceFileID>>
      _locations;
};

// Adds a .loc to the compiled functions wherever the source line changes, and a .file before the first use of a file.
void insert_loc_directives(Context &ctx);

} // namespace pepp::tc::asmb
