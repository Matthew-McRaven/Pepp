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

#include <functional>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/langs/asmb/streamer.hpp"

namespace pepp::tc::backend {

// Sets the location of the lines appended next. An ID without a location keeps the source line and drops the scope.
void set_current_location(asmb::StreamerBase &streamer, const tac::Function &fn, tac::SourceLocationID id);

// Generates code for each function definition, then appends the data. Must follow define_symbols().
// Reports each std::runtime_error as a diagnostic.
void append_module(DiagnosticTable &diagnostics, const tac::Module &module, asmb::StreamerBase &streamer,
                   const std::function<void(tac::Function &)> &codegen_function);

} // namespace pepp::tc::backend
