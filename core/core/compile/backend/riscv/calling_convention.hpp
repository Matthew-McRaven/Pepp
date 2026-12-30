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
#include "core/compile/ir_tac/module.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::riscv {

inline constexpr u8 word_bytes = 4;

// The register or stack offset holding one word of an argument or result.
struct WordLocation {
  // Null for a word on the stack.
  tac::Ref reg;
  // In bytes from the stack pointer at the call. 0 for a register.
  u32 stack_offset = 0;
  bool operator==(const WordLocation &) const = default;
};

struct ArgumentLocation {
  // If true, the only word is the address of the argument or result.
  bool is_indirect = false;
  // In address order. Empty for a record without members.
  std::vector<WordLocation> words = {};
  bool operator==(const ArgumentLocation &) const = default;
};

struct ArgumentLocations {
  // Indexed like Signature::params.
  std::vector<ArgumentLocation> arguments;
  ArgumentLocation result;
  // Counts of argument registers and stack bytes used, including the address of an indirect result.
  u32 register_count = 0;
  u32 stack_bytes = 0;
};

// Returns the locations under the ILP32 calling convention of the RISC-V psABI. Throws std::runtime_error for a
// floating-point type.
ArgumentLocations locate_arguments(const tac::Signature &signature, const tac::Module &module);

} // namespace pepp::tc::backend::riscv
