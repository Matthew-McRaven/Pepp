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

#include <string_view>
#include <vector>
#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/signature.hpp"
#include "core/integers.h"

namespace pepp::tc::backend::riscv {

inline constexpr u8 word_bytes = 4;

// Where the caller leaves one argument.
struct ArgumentLocation {
  // Null for an argument on the stack.
  tac::Ref reg;
  // In bytes from the stack pointer at the call. 0 for a register argument.
  u32 stack_offset = 0;
  bool operator==(const ArgumentLocation &) const = default;
};

// Throws std::runtime_error unless the argument or result is an integer or pointer of at most one word. The role is a
// noun phrase for the error (e.g., "an argument").
void check_word(const tac::AbiParam &param, std::string_view role);

// Returns the location of each argument under the ILP32 calling convention of the RISC-V psABI, indexed like
// Signature::params. Throws as check_word() does.
std::vector<ArgumentLocation> locate_arguments(const tac::Signature &signature);

} // namespace pepp::tc::backend::riscv
