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

#include <cstddef>
#include <string>
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Places the code of each function in order, then the module's data definitions. If the module defines main, startup
// code comes first, at the address that the OS calls. It calls main and returns its result to the OS. Callers must
// pass a module with each function in TAC form, and a streamer on a new context. Limits register
// allocation as lower_function() does. Throws as lower_function() and place_data() do.
void lower_module(const ssa::Module &module, Streamer<PepInstruction> &streamer,
                  std::size_t max_assignments = ralloc::default_max_assignments);
// Returns the module's assembly text. Throws as lower_module() does.
std::string lower_to_assembly(const ssa::Module &module, std::size_t max_assignments = ralloc::default_max_assignments);

} // namespace pepp::tc::backend::pep10
