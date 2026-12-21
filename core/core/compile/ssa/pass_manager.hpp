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

#include <span>
#include "core/compile/pass.hpp"

namespace pepp::tc::observe {
struct PassLog;
}

namespace pepp::tc::ssa {
struct Module;

// Run the pipeline, verifying and recording each pass. An empty log starts with the input snapshot.
// Callers must supply valid IL. The last run in a populated log must describe the incoming module.
// A failing pass may leave the module partly rewritten.
void run_passes(Module &module, std::span<const Pass> passes, observe::PassLog &log);

} // namespace pepp::tc::ssa
