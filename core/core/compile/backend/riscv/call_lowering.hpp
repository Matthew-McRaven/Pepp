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

#include "core/compile/ir_tac/module.hpp"

namespace pepp::tc::backend::riscv {

// Lowers calls, arguments, returns, blit and vastart, like LLVM's CallLowering. The result is in machine SSA form.
// Throws as locate_arguments() does.
void lower_calls(tac::Function &fn, tac::Module &module);

} // namespace pepp::tc::backend::riscv
