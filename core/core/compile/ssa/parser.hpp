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
#include <memory>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"

namespace pepp::tc::ssa {

// Reads the text form of the IL and returns, in order, the functions parsed without error. Reports each error at its
// location in the file, interns names in the Module, and adds the filenames in loc attributes to the SourceFileTable.
// The Module holds no functions yet, so the caller gets them. The layout determines the class of a pointer.
std::vector<std::unique_ptr<Function>> parse(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources,
                                             const c::DataLayout &layout, std::string_view text,
                                             support::SourceFileID file = {});

} // namespace pepp::tc::ssa
