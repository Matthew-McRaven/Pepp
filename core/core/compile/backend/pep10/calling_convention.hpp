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
#include "core/arch/pepx/isa/pep_registers.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/signature.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"

namespace pepp::bts {
struct CommonInformationEntry;
}

namespace pepp::tc::backend::pep10 {

// The registers that can hold a value, numbered for register allocation.
inline constexpr regalloc::RegisterID register_a{1}, register_x{2};
inline constexpr u8 register_count = 2;

constexpr pep::Register register_of(regalloc::RegisterID reg) {
  if (reg == register_a) return pep::Register::A;
  else if (reg == register_x) return pep::Register::X;
  else return pep::Register::INVALID;
}

inline constexpr u8 word_bytes = 2;

// CALL pushes the return address between the arguments and the callee's frame.
inline constexpr u32 return_address_bytes = 2;

// Returns the CIE shared by every function (DWARF 5 Section 6.4.1).
const pepp::bts::CommonInformationEntry &common_information_entry();

// Where the caller leaves one argument.
struct ArgumentLocation {
  // Null for an argument on the stack.
  regalloc::RegisterID reg;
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

// Returns true for an aggregate result or one wider than A and X together.
bool returns_in_memory(const tac::Signature &signature, const DataLayout &layout);

// Returns where the caller leaves each argument under the Pep/10 calling convention. The first argument goes in A if it
// fits a word, is not byval and the function is not variadic. The others go on the stack in order from the lowest
// address, each in whole words with the most significant word first, as in memory. If the result is returned in memory,
// a hidden pointer to that memory comes before the stack arguments, at offset 0. Otherwise the result is in A, and a
// 4-byte one has its high word in X. The callee may overwrite A, X, the flags and its stack arguments.
ArgumentLocations locate_arguments(const tac::Signature &signature, const tac::Module &module);

} // namespace pepp::tc::backend::pep10
