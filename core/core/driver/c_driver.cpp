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

#include "core/driver/c_driver.hpp"
#include <filesystem>
#include <fmt/format.h>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/codegen_module.hpp"
#include "core/compile/backend/riscv/codegen_module.hpp"
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/pass_manager.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "core/langs/asmb/loc_directives.hpp"
#include "core/langs/c/ast/printer.hpp"
#include "core/langs/c/debug_info/debug_info.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/tac/printer.hpp"
#include "core/resources/crt/crt.hpp"

namespace pepp::tc {

DriverResult compile_module(const support::SourceFileTable &sources, tac::Module &module,
                            const CDriverOptions &options) {
  remarks::PassLog own_log;
  remarks::PassLog &log = options.log ? *options.log : own_log;
  const tac::PassRunOptions run_options{.records_tac = options.log != nullptr, .verify_each = options.verify_each};
  std::vector<Pass> remark_passes;
  if (options.log) remark_passes = tac::default_passes(options.level, module.subtarget.layout, options.opt_bisect);
  tac::PassContext context(sources, std::move(remark_passes));

  // Lowering writes SSA form, but an IL file can be in non-SSA form.
  tac::run_passes(module, tac::ssa_repair_passes(module.form), log, context, run_options);
  const auto optimizations = tac::build_module_optimization_pipeline(options.level, options.opt_bisect);
  tac::run_passes(module, optimizations, log, context, run_options);
  if (options.tac) *options.tac = tac::to_string(module, sources, options.tac_options);
  if (!options.needs_object) return {};
  const auto codegen = tac::build_codegen_pipeline(options.level, module.subtarget.layout, options.opt_bisect);
  tac::run_passes(module, codegen, log, context, run_options);
  auto object = codegen_to_object(module, options.debug_files, options.formatting, options.codegen_options, sources);
  if (object) return std::move(*object);
  DriverResult rejected;
  rejected.diagnostics = std::move(object.error());
  return rejected;
}

void add_default_include_paths(c::CompileContext &ctx, const std::string &resource_dir) {
  std::string include_dir(c::builtin_include_dir);
  if (resource_dir.empty()) {
    const auto &sources = crt::sources();
    for (const auto &path : sources.enumerate_files("builtin")) {
      auto text = sources.read_file(path);
      if (!text) throw std::logic_error(fmt::format("cannot read the standard header {}", path));
      const auto name = std::filesystem::path(path).filename().string();
      ctx.vfs().add_file(fmt::format("{}/{}", include_dir, name), std::move(*text));
    }
  } else include_dir = (std::filesystem::path(resource_dir) / "builtin").generic_string();
  ctx.options().include_dirs.push_back({.path = std::move(include_dir), .is_system = true});
}

std::expected<DriverResult, DiagnosticTable>
codegen_to_object(tac::Module &module, const asmb::DebugLineFiles &debug_files, const FormattingOptions &formatting,
                  const backend::CodeGenOptions &options, const support::SourceFileTable &sources) {
  auto context = std::make_unique<asmb::Context>();
  context->sources() = sources;
  const bool is_riscv = module.subtarget.layout.arch == Architecture::RISCV;
  DiagnosticTable diagnostics;
  if (is_riscv) {
    asmb::Streamer<asmb_riscv::Instruction> streamer{*context};
    backend::riscv::codegen_module(diagnostics, module, streamer);
  } else {
    asmb::Streamer<asmb_pep::Instruction> streamer{*context};
    backend::pep10::codegen_module(diagnostics, module, streamer, options);
  }
  if (diagnostics.count(Severity::Error) > 0) return std::unexpected(std::move(diagnostics));
  if (debug_files.loc_directives) insert_loc_directives(*context);
  auto files = debug_files;
  files.origin = asmb::AssemblyOrigin::Compiler;
  if (is_riscv) return assemble_riscv(files, module.subtarget.extensions, formatting, std::move(context));
  files.cie = &backend::pep10::common_information_entry();
  return assemble_pep10(files, formatting, std::move(context));
}

namespace {

// Returns nullopt after reporting an error, including a failure to open the source.
std::optional<c::TranslationUnit> parse(c::CompileContext &ctx, c::Preprocessor &pp,
                                        const std::expected<void, c::PPError> &opened) {
  if (!opened) {
    report_error(ctx, opened.error());
    return std::nullopt;
  }
  auto unit = c::Parser(ctx, pp).parse_translation_unit();
  if (ctx.has_errors()) return std::nullopt;
  else return unit;
}

} // namespace

DriverResult compile(c::CompileContext &ctx, c::Preprocessor &pp, const std::expected<void, c::PPError> &opened,
                     const CDriverOptions &options) {
  const auto unit = parse(ctx, pp, opened);
  if (unit && options.ast) *options.ast = to_string(*unit, ctx);
  tac::Module module;
  auto module_options = options;
  std::optional<c::DebugInfo> debug_info;
  if (options.debug_files.debug_info) module_options.debug_files.entries = &debug_info.emplace(ctx).tree();
  if (unit && options.needs_tac) lower_to_tac(ctx, *unit, module, debug_info ? &*debug_info : nullptr);

  DriverResult result;
  if (options.needs_tac && !ctx.has_errors()) result = compile_module(ctx.sources(), module, module_options);
  result.diagnostics.merge(ctx.diagnostics());
  result.context->sources() = ctx.sources();
  return result;
}

} // namespace pepp::tc
