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
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/resources/crt/crt.hpp"

namespace pepp::tc::c {
namespace {

// Runs the passes on the module, then lowers it to an object unless the options stop before code generation.
DriverResult compile_module(const CompileContext &ctx, ssa::Module &module, const CDriverOptions &options) {
  observe::PassLog own_log;
  observe::PassLog &log = options.log ? *options.log : own_log;
  const ssa::PassRunOptions run_options{.records_il = options.log != nullptr};
  std::vector<Pass> remark_passes;
  if (options.log) remark_passes = ssa::default_passes(options.level, ctx.layout(), options.opt_bisect);
  ssa::PassContext context(ctx.sources(), std::move(remark_passes));

  const auto optimizations = ssa::build_module_optimization_pipeline(options.level, options.opt_bisect);
  ssa::run_passes(module, optimizations, log, context, run_options);
  if (options.il) *options.il = ssa::to_string(module, ctx.sources());
  if (!options.needs_object) return {};
  const auto codegen = ssa::build_codegen_pipeline(options.level, ctx.layout(), options.opt_bisect);
  ssa::run_passes(module, codegen, log, context, run_options);
  auto object = lower_to_object(module, options.debug_files, options.formatting, options.codegen_options);
  if (object) return std::move(*object);
  DriverResult rejected;
  rejected.diagnostics = std::move(object.error());
  return rejected;
}

} // namespace

void add_default_include_paths(CompileContext &ctx, const std::string &resource_dir) {
  std::string include_dir(builtin_include_dir);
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

void compile_to_ssa(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                    ssa::Module &module) {
  if (!opened) return report_error(ctx, opened.error());
  const auto unit = Parser(ctx, pp).parse_translation_unit();
  if (!ctx.has_errors()) lower_to_ssa(ctx, unit, module);
}

std::expected<DriverResult, DiagnosticTable> lower_to_object(const ssa::Module &module,
                                                             const DebugLineFiles &debug_files,
                                                             const FormattingConfig &fmtcfg,
                                                             const backend::pep10::CodeGenOptions &options) {
  auto context = std::make_unique<AsmbContext>();
  Streamer<PepInstruction> streamer{*context};
  DiagnosticTable diagnostics;
  backend::pep10::lower_module(diagnostics, module, streamer, options);
  if (diagnostics.count(Severity::Error) > 0) return std::unexpected(std::move(diagnostics));
  return assemble_pep10(debug_files, fmtcfg, std::move(context));
}

DriverResult compile(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                     const CDriverOptions &options) {
  ssa::Module module;
  compile_to_ssa(ctx, pp, opened, module);

  DriverResult result;
  if (!ctx.has_errors()) result = compile_module(ctx, module, options);
  result.diagnostics.merge(ctx.diagnostics());
  result.context->sources() = ctx.sources();
  return result;
}

} // namespace pepp::tc::c
