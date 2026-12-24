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
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

struct CodeGenOptions {
  std::size_t max_assignments = ralloc::default_max_assignments;
  bool remove_redundant_loads = false;
  bool peephole = false;
};

// Places each function's code in a MachineFunction, then the data definitions. Callers must pass functions in TAC form
// and a streamer on a new context. If the table then has errors, do not use the lines.
void lower_module(DiagnosticTable &diagnostics, const ssa::Module &module, Streamer<PepInstruction> &streamer,
                  const CodeGenOptions &options = {});

} // namespace pepp::tc::backend::pep10
