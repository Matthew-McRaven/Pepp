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

#include <functional>
#include <string>
#include <string_view>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"

namespace pepp::tc {

using PresumedLocationOf = std::function<support::PresumedLocation(const support::SourceLocation &)>;

// Returns one line per diagnostic or note (e.g., "main.c:1:5: error: ...").
// If the source file is not found, the default is used instead.
std::string format_diagnostics(const DiagnosticTable &diagnostics, const support::SourceFileTable &sources,
                               std::string_view default_file = {}, Severity least_severity = Severity::Note,
                               const PresumedLocationOf &presumed_location = {});

} // namespace pepp::tc
