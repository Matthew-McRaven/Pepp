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
#include <string>
#include "core/compile/backend/pep10/codegen_options.hpp"
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/error.hpp"

namespace pepp::tc::observe {
struct PassLog;
}

namespace pepp::tc::c {
class Preprocessor;

struct CDriverOptions {
  ssa::OptimizationLevel level = ssa::OptimizationLevel::O0;
  // Assigning `level` later does not update this member.
  backend::pep10::CodeGenOptions codegen_options = backend::pep10::default_codegen_options(level);
  ssa::OptBisect opt_bisect;
  DebugLineFiles debug_files;
  FormattingConfig formatting;
  // If false, stop before code generation and return a result without an ELF file.
  bool needs_object = true;
  // If set, receives the IL before code generation.
  std::string *il = nullptr;
  // If set, receives IL counts and remarks. The log must be empty.
  observe::PassLog *log = nullptr;
};

// Appends the directory of the standard headers to the include search path. Call before opening the source. A resource
// directory needs a VirtualFS fallback which reads the disk.
void add_default_include_paths(CompileContext &ctx, const std::string &resource_dir = {});

// Parses the preprocessor's source and appends its IL to the module. Reports errors, including a failure to open the
// source, in the context's diagnostics. If the context has errors, do not use the module.
void compile_to_ssa(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                    ssa::Module &module);

// Lowers a module in TAC form to a Pep/10 object, or returns the diagnostics of lower_module() if they have errors.
std::expected<DriverResult, DiagnosticTable> lower_to_object(const ssa::Module &module,
                                                             const DebugLineFiles &debug_files,
                                                             const FormattingConfig &,
                                                             const backend::pep10::CodeGenOptions &options = {});

// Runs the passes on a module in general or SSA form, then lowers it to a Pep/10 object. Throws on unsupported input.
DriverResult compile_module(const support::SourceFileTable &sources, ssa::Module &module,
                            const CDriverOptions &options);

// Targets Pep/10 and throws on unsupported input. The result's context->sources() holds the files of the diagnostics.
DriverResult compile(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                     const CDriverOptions &options);

} // namespace pepp::tc::c
