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
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

class CompileContext;

// Report at the original site. Notes for its macro expansions come first, then the extra notes.
void report_diagnostic(CompileContext &ctx, SourceSite site, Severity severity, std::string message,
                       std::vector<DiagnosticNote> notes = {});

} // namespace pepp::tc::c
