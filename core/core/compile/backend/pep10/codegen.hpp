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
#include "core/compile/ssa/module.hpp"
#include "core/langs/asmb/context.hpp"

namespace pepp::tc::backend::pep10 {

struct Options {
  // The function that address 0 calls, whose result goes to the return-value slot of the OS. If empty, no startup code
  // is placed.
  std::string_view entry;
};

// Appends the module's functions, then its data definitions, to the context as Pep/10 assembler IR. A definition is
// a label followed by .BYTE, .WORD, .BLOCK and .ASCII lines. Every temporary lives in the stack frame and
// each instruction reloads its operands, so the code is slow and large. Arguments go on the stack, the caller pops
// them, and a result returns in A.
//
// Throws std::runtime_error for values wider than 16 bits, floating-point, blit, variadic arguments, aggregates,
// thread-local data, and multiplication, division, remainder or a shift by a variable, which ssa::expand_libcalls must
// turn into calls first.
void lower(AsmbContext &ctx, const ssa::Module &module, const Options &options = {});

} // namespace pepp::tc::backend::pep10
