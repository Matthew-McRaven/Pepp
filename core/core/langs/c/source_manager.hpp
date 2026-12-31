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

#include "core/compile/source/line_directives.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/integers.h"
#include "core/langs/c/expansion_table.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

struct Token;

// Location lookup for macro expansions and line control.
class SourceManager {
public:
  void clear();
  void add_line_directive(support::SourceFileID file, u32 first_line, support::PresumedLocation location);
  ExpansionID add_expansion(const Expansion &expansion);
  const Expansion &expansion(ExpansionID id) const;
  // Returns the outermost ancestor of an expansion, or the expansion itself if it has none.
  ExpansionID root_expansion(ExpansionID id) const;
  // Returns the location of the outermost macro invocation, or the site's own outside any macro.
  support::SourceLocation expansion_location(const SourceSite &site) const;
  // Apply line control to the token's expansion location.
  support::PresumedLocation presumed_location(const Token &tok) const;
  support::PresumedLocation presumed_location(const support::SourceLocation &location) const;
  u32 presumed_line(const Token &tok) const;
  support::SourceFileID presumed_file(const Token &tok) const;

private:
  support::LineDirectives _line_directives;
  ExpansionTable _expansions;
};

} // namespace pepp::tc::c
