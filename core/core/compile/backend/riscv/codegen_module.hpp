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

#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

namespace pepp::tc::backend::riscv {

// Appends RV32I lines for the module, rewriting its functions. Callers must pass legalized SSA form.
void codegen_module(DiagnosticTable &diagnostics, tac::Module &module,
                    asmb::Streamer<asmb_riscv::Instruction> &streamer);

} // namespace pepp::tc::backend::riscv
