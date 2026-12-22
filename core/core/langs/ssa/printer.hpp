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
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

// Returns the text form of the function. The Module must hold the function's names, and the SourceFileTable must hold
// the files of the function's locations. The Module's layout sets the class of a pointer operand other than a
// temporary.
std::string to_string(const Function &fn, const Module &module, const support::SourceFileTable &sources);

// Returns the IL text preceding the function definitions.
std::string module_preamble(const Module &module);

// Returns the text form of the Module, with its target first, then its types, declarations, data definitions and
// functions. If data_layout_name() returns an empty string, omits the target. The SourceFileTable must hold the files
// of the functions' locations.
std::string to_string(const Module &module, const support::SourceFileTable &sources);

} // namespace pepp::tc::ssa
