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

namespace {
// Returns FallThrough for a call, since control returns to the next line.
ControlFlow control_flow_of(pep::SharedOpBehavior behavior) {
  using enum pep::SharedOpBehavior;
  switch (behavior) {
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
} // namespace

LineControlFlow PepControlFlow::control_flow(const Line &line) {
  const Operand &operand = line.instruction.operand;
  LineControlFlow ret{.flow = control_flow_of(line.instruction.row->behavior), .operand = operand};
  if (!is_branch(ret.flow)) return ret;
  else if (line.instruction.mode == pep::AddrMode::I) ret.branch_target = lone_symbol(operand);
  else if (line.instruction.mode == pep::AddrMode::X) ret.jump_table = lone_symbol(operand);
  return ret;
}

} // namespace pepp::tc
