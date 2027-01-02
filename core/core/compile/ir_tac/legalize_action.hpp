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

#include "core/integers.h"

namespace pepp::tc {
struct Subtarget;
}

namespace pepp::tc::tac {

struct Function;
struct Ins;

enum class LegalizeAction : u8 {
  // The backend selects instructions for the operation.
  Legal,
  // Rewrite as operations of a narrower class.
  Expand,
  // Call a compiler-rt function.
  LibCall,
};

// Returns the action for an instruction, or Legal if the target's table has no row for it.
LegalizeAction operation_action(const Subtarget &subtarget, const Function &fn, const Ins &ins);

} // namespace pepp::tc::tac
