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

#include "core/compile/source/source_table.hpp"
#include "core/integers.h"
#include "core/langs/c/expansion_table.hpp"
#include "core/langs/c/line_table.hpp"

namespace pepp::tc::c {

struct Token;

// The file and line reported for a token, derived from its #line directives and macro expansions.
class SourceManager {
public:
  void clear();
  void add_line_directive(support::SourceFileID file, u32 first_line, i64 delta, support::SourceFileID display_file);
  ExpansionID add_expansion(const Expansion &expansion);
  const Expansion &expansion(ExpansionID id) const;
  // Returns the outermost ancestor of an expansion, or the expansion itself if it has none.
  ExpansionID root_expansion(ExpansionID id) const;
  // Returns the location #line lookups use for a token, which is its outermost macro call if it came from one.
  support::SourceLocation root_location(const Token &tok) const;
  // Returns the line and file a token reports, after #line renumbering.
  u32 line_of(const Token &tok) const;
  support::SourceFileID file_of(const Token &tok) const;

private:
  // Returns the line where the root location was written, before #line renumbering.
  u32 root_line(const Token &tok) const;

  LineTable _lines;
  ExpansionTable _expansions;
};

} // namespace pepp::tc::c
