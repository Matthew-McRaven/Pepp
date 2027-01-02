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
#include "core/langs/c/expansion_table.hpp"

namespace pepp::tc::c {

struct Token;

// A source location and its macro expansion, before #line remapping.
struct SourceSite {
  SourceSite() = default;
  SourceSite(support::SourceLocation location, ExpansionID expansion = {}) : location(location), expansion(expansion) {}
  SourceSite(const Token &tok);
  // Returns false for the default site. A token of a macro defined from a string has no file, only an expansion.
  explicit operator bool() const { return location.file || expansion; }
  bool operator==(const SourceSite &) const = default;

  support::SourceLocation location;
  ExpansionID expansion;
};

} // namespace pepp::tc::c
