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
  // If not empty, the first lines call the function with this name and store its result in the return-value slot of
  // the OS, so that address 0 runs it.
  std::string_view entry;
};

// Appends the module's functions, then its data definitions, to the context as Pep/10 assembler IR. A definition is
// a label followed by .BYTE, .WORD, .BLOCK and .ASCII lines. Every temporary lives in the stack frame and
// each instruction reloads its operands, so the code is slow and large. Arguments go on the stack, the caller pops
// them, and a result returns in A.
//
// Throws std::runtime_error for input it cannot lower: values wider than 16 bits, floating-point, blit, variadic
// arguments, aggregates and thread-local data. It also rejects multiplication, division, remainder and a shift by a
// variable, which ssa::expand_libcalls must turn into calls first.
void lower(AsmbContext &ctx, const ssa::Module &module, const Options &options = {});

} // namespace pepp::tc::backend::pep10
