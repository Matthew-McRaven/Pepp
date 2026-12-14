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

#include <string>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/langs/c/expansion_table.hpp"

namespace pepp::tc::c {

class CompileContext;
struct Token;

// A diagnostic site before resolving macro notes or line directives.
struct ErrorSite {
  ErrorSite() = default;
  ErrorSite(support::SourceLocation location, ExpansionID expansion = {}) : location(location), expansion(expansion) {}
  ErrorSite(const Token &tok);

  support::SourceLocation location;
  ExpansionID expansion;
};

// Report at the original site and append notes for its macro expansions.
void report_diagnostic(CompileContext &ctx, ErrorSite site, Severity severity, std::string message);

} // namespace pepp::tc::c
