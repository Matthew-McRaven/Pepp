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

#include "core/compile/ir_ssa/function.hpp"

namespace pepp::tc::ssa {

// Call f on each of the instruction's operands, left to right, including null Refs. For a call site, calls f on each
// argument instead of the site's Ref. Each Call Ref must be valid per Function::is_valid(). With a non-const
// instruction, f may replace the operands, call arguments included.
template <typename Instruction, typename F> void for_each_operand(const Function &fn, Instruction &ins, F &&f) {
  for (auto &arg : ins.args) {
    if (arg.kind == RefKind::Call)
      // Declared like the operand, so it is const for a const instruction.
      for (decltype(arg) passed : fn.calls[arg.index].args) f(passed);
    else f(arg);
  }
}

// Call f on each non-null operand of the jump, left to right. Callers must visit the arguments of the targets
// themselves.
template <typename F> void for_each_operand(const Jump &jump, F &&f) {
  for (const Ref operand : {jump.arg, jump.rhs})
    if (operand) f(operand);
}

} // namespace pepp::tc::ssa
