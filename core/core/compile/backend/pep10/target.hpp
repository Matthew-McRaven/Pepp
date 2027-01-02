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

#include "core/compile/ir_machine/machine_liveness.hpp"
#include "core/compile/ir_tac/predicate.hpp"
#include "core/integers.h"
#include "core/langs/asmb_pep/pep_control_flow.hpp"

namespace pepp::tc::backend::pep10 {

struct Pep10Target : asmb_pep::PepControlFlow {
  using RegisterMask = u8;
  static u8 opcode(const MachineIR &line);
  // A callee may read its first argument from A. A caller may read a result from A and X.
  static u8 registers_read(const Line &line);
  // A callee may overwrite A, X and the flags.
  static u8 registers_written(const Line &line);
};
static_assert(LivenessTarget<Pep10Target>);

// Returns false for ult, since BRC branches only on uge. Selection may still swap the operands to branch on uge.
bool is_predicate_legal(tac::Predicate predicate);

} // namespace pepp::tc::backend::pep10
