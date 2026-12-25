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
#include <expected>
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/error.hpp"

namespace pepp::tc::c {
class Preprocessor;

// Parses the preprocessor's source and appends its IL to the module. Reports errors, including a failure to open the
// source, in the context's diagnostics. If the context has errors, do not use the module.
void compile_to_ssa(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                    ssa::Module &module);

// Lowers a module in TAC form to a Pep/10 object, or returns the diagnostics of lower_module() if they have errors.
std::expected<DriverResult, DiagnosticTable> lower_to_object(const ssa::Module &module,
                                                             const DebugLineFiles &debug_files,
                                                             const FormattingConfig &,
                                                             const backend::pep10::CodeGenOptions &options = {});

} // namespace pepp::tc::c
