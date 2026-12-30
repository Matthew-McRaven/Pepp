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
#include "core/compile/backend/codegen_options.hpp"
#include "core/compile/backend/pep10/codegen_module.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/tac/printer.hpp"

namespace pepp::tc::remarks {
struct PassLog;
}

namespace pepp::tc::c {
class Preprocessor;
}

namespace pepp::tc {

struct CDriverOptions {
  tac::OptimizationLevel level = tac::OptimizationLevel::O0;
  // Assigning `level` later does not update this member.
  backend::CodeGenOptions codegen_options = backend::default_codegen_options(level);
  tac::OptBisect opt_bisect;
  asmb::DebugLineFiles debug_files;
  FormattingOptions formatting;
  // If false, stop after parsing and return a result without an ELF file.
  bool needs_tac = true;
  // If false, stop before code generation and return a result without an ELF file.
  bool needs_object = true;
  // If set, receives the printed syntax tree of a valid program.
  std::string *ast = nullptr;
  // Sets PassRunOptions::verify_each. If false, verify the IL only at the end of each pass pipeline.
  bool verify_each = false;
  // If set, receives the IL before code generation.
  std::string *tac = nullptr;
  tac::PrintOptions tac_options;
  // If set, receives IL counts and remarks. The log must be empty.
  remarks::PassLog *log = nullptr;
};

// Appends the directory of the standard headers to the include search path. Call before opening the source. A resource
// directory needs a VirtualFS fallback which reads the disk.
void add_default_include_paths(c::CompileContext &ctx, const std::string &resource_dir = {});

// Generates an object for the module's target, or returns the errors of codegen_module(). Rewrites a RISC-V module.
// Callers must pass a Pep/10 module out of SSA form, and a RISC-V module in SSA form. The object has source lines only
// if the table holds the module's files.
std::expected<DriverResult, DiagnosticTable>
codegen_to_object(tac::Module &module, const asmb::DebugLineFiles &debug_files, const FormattingOptions &,
                  const backend::CodeGenOptions &options = {}, const support::SourceFileTable &sources = {});

// Runs the passes on a module in non-SSA or SSA form, then generates an object for its target.
DriverResult compile_module(const support::SourceFileTable &sources, tac::Module &module,
                            const CDriverOptions &options);

// Compiles for the target of the context. The result's context->sources() holds the files of the diagnostics.
DriverResult compile(c::CompileContext &ctx, c::Preprocessor &pp, const std::expected<void, c::PPError> &opened,
                     const CDriverOptions &options);

} // namespace pepp::tc
