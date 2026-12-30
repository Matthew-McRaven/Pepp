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
#include "core/langs/asmb/streamer.hpp"

namespace pepp::tc::backend {

// Appends the module's data definitions in order, with a .SECTION line before the first and before each change of
// section. Omits available_externally definitions. Callers must pass a streamer on a context given to define_symbols().
// Throws std::runtime_error for thread storage, a non-default section, or a run of zero bytes larger than the address
// space.
void append_data(const tac::Module &module, asmb::StreamerBase &streamer);

} // namespace pepp::tc::backend
