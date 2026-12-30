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

#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

namespace pepp::tc::backend::riscv {

// Appends the function's label and code. Must follow lower_frame(), and define_symbols() on the streamer's context.
void append_function(const tac::Function &fn, const tac::Module &module,
                     asmb::Streamer<asmb_riscv::Instruction> &streamer);

} // namespace pepp::tc::backend::riscv
