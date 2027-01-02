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
#include "core/compile/ir_machine/machine_cfg.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::asmb_pep {

// Returns FallThrough for a call, since control returns to the next line.
ControlFlow control_flow_of(pep::SharedOpBehavior behavior);

struct PepControlFlow {
  using Line = InstructionLine;
  static LineControlFlow control_flow(const Line &line);
};
static_assert(ControlFlowTarget<PepControlFlow>);

} // namespace pepp::tc::asmb_pep
