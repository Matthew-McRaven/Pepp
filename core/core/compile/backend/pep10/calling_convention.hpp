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

#include <vector>
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/signature.hpp"
#include "core/compile/ralloc/register_assignment.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::pep10 {

// The registers that can hold a value, numbered for register allocation.
inline constexpr ralloc::RegisterID register_a{1}, register_x{2};

// Where the caller leaves one argument.
struct ArgumentLocation {
  // Memory for an argument on the stack.
  ralloc::RegisterID reg;
  // The bytes from the stack pointer just before CALL to the argument. 0 for an argument in a register.
  u32 stack_offset = 0;
  bool operator==(const ArgumentLocation &) const = default;
};

struct ArgumentLocations {
  // Indexed by position in Signature::params.
  std::vector<ArgumentLocation> arguments;
  // How many bytes the caller pushes and pops.
  u32 stack_bytes = 0;
};

// Returns the argument locations of a call, shared by the caller and the callee. A function returning an aggregate
// takes a hidden pointer to the result at stack offset 0, below its arguments. Callers must pass the module holding the
// signature's aggregate types.
ArgumentLocations locate_arguments(const ssa::Signature &signature, const ssa::Module &module);

} // namespace pepp::tc::backend::pep10
