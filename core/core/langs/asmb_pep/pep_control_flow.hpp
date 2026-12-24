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

namespace pepp::tc {

struct PepControlFlow {
  using Line = PepInstructionLine;
  static ControlFlow control_flow(const Line &line);
  static const core::symbol::Entry *branch_target(const Line &line);
  static Operand operand(const Line &line);
  static const core::symbol::Entry *jump_table(const Line &line);
};
static_assert(ControlFlowTarget<PepControlFlow>);

} // namespace pepp::tc
