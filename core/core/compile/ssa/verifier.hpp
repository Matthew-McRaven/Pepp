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

#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// A rule broken by a Function.
enum class VerifierErrorCode : u8 {
  // A jump target is not a block of the function.
  Block_Invalid,
  // For the next two, the argument is the target's name without its sigil.
  Start_Targeted,
  // A jump passes more or fewer arguments than its target has parameters.
  Argument_Count,
  // A ret has a value but its function has no result, or the reverse.
  Return_Mismatch,
};

// A rule broken by an instruction or jump.
struct VerifierError {
  VerifierErrorCode code;
  const Block *block;
  // An index into block->ins, or block->ins.size() for the jump.
  u32 ins;
  // The name quoted by the message, or empty.
  std::string argument;
};

// Returns the function's errors in block order. The Module must hold the function's names.
std::vector<VerifierError> verify(const Function &fn, const Module &module);
std::string to_string(VerifierErrorCode code, std::string_view argument = {});

} // namespace pepp::tc::ssa
