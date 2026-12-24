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
#include "core/langs/asmb_pep/pep_control_flow.hpp"

namespace pepp::tc {

ControlFlow PepControlFlow::control_flow(const Line &line) {
  using enum pep::SharedOpBehavior;
  switch (line.instruction.row->behavior) {
  case BR: return ControlFlow::UnconditionalBranch;
  case BRLE: [[fallthrough]];
  case BRLT: [[fallthrough]];
  case BREQ: [[fallthrough]];
  case BRNE: [[fallthrough]];
  case BRGE: [[fallthrough]];
  case BRGT: [[fallthrough]];
  case BRV: [[fallthrough]];
  case BRC: return ControlFlow::ConditionalBranch;
  case RET: [[fallthrough]];
  case RETN: [[fallthrough]];
  case SRET: [[fallthrough]];
  case RETTR: [[fallthrough]];
  case STOP: return ControlFlow::Return;
  default: return ControlFlow::FallThrough;
  }
}

const core::symbol::Entry *PepControlFlow::branch_target(const Line &line) {
  return line.instruction.mode == pep::AddrMode::I ? lone_symbol(line.instruction.operand) : nullptr;
}

Operand PepControlFlow::operand(const Line &line) { return line.instruction.operand; }

const core::symbol::Entry *PepControlFlow::jump_table(const Line &line) {
  return line.instruction.mode == pep::AddrMode::X ? lone_symbol(line.instruction.operand) : nullptr;
}

} // namespace pepp::tc
