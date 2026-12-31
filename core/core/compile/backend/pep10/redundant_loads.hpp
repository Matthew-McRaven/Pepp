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

#include "core/compile/ir_machine/line/function.hpp"
#include "core/langs/asmb/context.hpp"

namespace pepp::tc::backend::pep10 {

// Deletes each load whose register already holds the value on every path, after GCC's -fgcse-after-reload.
// Assumes selected code, where each label has a line of its own. Callers must pass the context that made the function.
void remove_redundant_loads(MachineFunction &function, asmb::Context &ctx);

} // namespace pepp::tc::backend::pep10
