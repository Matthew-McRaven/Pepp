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
#include <string_view>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

// Reads the text form of the IL and appends each error-free declaration and definition to the Module in text order. A
// target sets the Module's layout. Reports each error at its location in the file, and adds the filenames in loc
// attributes to the SourceFileTable.
void parse(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
           support::SourceFileID file = {});

} // namespace pepp::tc::ssa
