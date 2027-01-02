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

// Lays out the frame and inserts the prologue and epilogues. Must follow allocate_registers().
// Throws std::runtime_error for a frame of 2 GiB or a slot aligned to more than 16 bytes.
void lower_frame(tac::Function &fn);

} // namespace pepp::tc::backend::riscv
