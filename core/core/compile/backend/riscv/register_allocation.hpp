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

namespace pepp::tc::backend::riscv {

// Replaces temporaries and block parameters by registers and stack slots, after QBE's spill and rega. Must follow
// select_instructions(). Throws std::runtime_error if the stack slots exceed max_spill_bytes.
void allocate_registers(tac::Function &fn);

} // namespace pepp::tc::backend::riscv
