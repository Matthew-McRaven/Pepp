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
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"

namespace pepp::tc::tac {

struct PrintOptions {
  // If false, omit source locations.
  bool debug_info = true;
};

// The Module must hold the function's names, and its layout sets the class of each non-temporary pointer operand.
std::string to_string(const Function &fn, const Module &module, const support::SourceFileTable &sources,
                      PrintOptions options = {});

// Returns the IL text preceding the function definitions.
std::string module_preamble(const Module &module);

// Omits the target if data_layout_name() returns an empty string.
std::string to_string(const Module &module, const support::SourceFileTable &sources, PrintOptions options = {});

} // namespace pepp::tc::tac
