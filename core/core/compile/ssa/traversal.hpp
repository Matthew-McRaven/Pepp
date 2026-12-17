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

#include "core/compile/ssa/function.hpp"

namespace pepp::tc::ssa {

// Call f on each of the instruction's operands, left to right, including null Refs. For a call site, calls f on each
// argument instead of the site's Ref. Each Call Ref must be valid per Function::is_valid().
template <typename F> void for_each_operand(const Function &fn, const Ins &ins, F &&f) {
  for (const Ref arg : ins.args) {
    if (arg.kind == RefKind::Call)
      for (const Ref passed : fn.calls[arg.index].args) f(passed);
    else f(arg);
  }
}

} // namespace pepp::tc::ssa
