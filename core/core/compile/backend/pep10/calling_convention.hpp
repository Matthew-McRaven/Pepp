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
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::pep10 {

// The registers that can hold a value, numbered for register allocation.
inline constexpr ralloc::RegisterID register_a{1}, register_x{2};
inline constexpr u8 register_count = 2;

inline constexpr u8 word_bytes = 2;

// CALL pushes the return address between the arguments and the callee's frame.
inline constexpr u32 return_address_bytes = 2;

// Where the caller leaves one argument.
struct ArgumentLocation {
  // Null for an argument on the stack.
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

// Returns true for an aggregate result or one wider than 4 bytes, for which the caller passes a hidden pointer to
// memory. Otherwise the result is in A, and a 4-byte one has its high word in X, so truncation to int reads A alone.
bool returns_in_memory(const ssa::Signature &signature, const DataLayout &layout);

// A first argument of at most 2 bytes goes in A, unless it is byval or the function is variadic. The rest go on the
// stack, after any hidden pointer at offset 0, most significant word first as in memory. Callers must pass the module
// holding the signature's aggregate types.
ArgumentLocations locate_arguments(const ssa::Signature &signature, const ssa::Module &module);

} // namespace pepp::tc::backend::pep10
