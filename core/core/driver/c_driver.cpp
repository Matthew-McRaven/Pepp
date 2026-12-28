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
#include "core/compile/backend/pep10/codegen_module.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/langs/c/ast/printer.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/resources/crt/crt.hpp"

namespace pepp::tc::c {

DriverResult compile_module(const support::SourceFileTable &sources, ssa::Module &module,
                            const CDriverOptions &options) {
  observe::PassLog own_log;
  observe::PassLog &log = options.log ? *options.log : own_log;
  const ssa::PassRunOptions run_options{.records_il = options.log != nullptr, .verify_each = options.verify_each};
  std::vector<Pass> remark_passes;
  if (options.log) remark_passes = ssa::default_passes(options.level, module.layout, options.opt_bisect);
  ssa::PassContext context(sources, std::move(remark_passes));

  // Lowering writes SSA form, but an IL file can be in general form.
  ssa::run_passes(module, ssa::ssa_repair_passes(module.form), log, context, run_options);
  const auto optimizations = ssa::build_module_optimization_pipeline(options.level, options.opt_bisect);
  ssa::run_passes(module, optimizations, log, context, run_options);
  if (options.il) *options.il = ssa::to_string(module, sources);
  if (!options.needs_object) return {};
  const auto codegen = ssa::build_codegen_pipeline(options.level, module.layout, options.opt_bisect);
  ssa::run_passes(module, codegen, log, context, run_options);
  auto object = lower_to_object(module, options.debug_files, options.formatting, options.codegen_options);
  if (object) return std::move(*object);
  DriverResult rejected;
  rejected.diagnostics = std::move(object.error());
  return rejected;
}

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

std::expected<DriverResult, DiagnosticTable> lower_to_object(const ssa::Module &module,
                                                             const DebugLineFiles &debug_files,
                                                             const FormattingConfig &fmtcfg,
                                                             const backend::CodeGenOptions &options) {
  auto context = std::make_unique<AsmbContext>();
  Streamer<PepInstruction> streamer{*context};
  DiagnosticTable diagnostics;
  backend::pep10::codegen_module(diagnostics, module, streamer, options);
  if (diagnostics.count(Severity::Error) > 0) return std::unexpected(std::move(diagnostics));
  return assemble_pep10(debug_files, fmtcfg, std::move(context));
}

namespace {

// Returns nullopt after reporting an error, including a failure to open the source.
std::optional<TranslationUnit> parse(CompileContext &ctx, Preprocessor &pp,
                                     const std::expected<void, PPError> &opened) {
  if (!opened) {
    report_error(ctx, opened.error());
    return std::nullopt;
  }
  auto unit = Parser(ctx, pp).parse_translation_unit();
  if (ctx.has_errors()) return std::nullopt;
  else return unit;
}

} // namespace

DriverResult compile(CompileContext &ctx, Preprocessor &pp, const std::expected<void, PPError> &opened,
                     const CDriverOptions &options) {
  const auto unit = parse(ctx, pp, opened);
  if (unit && options.ast) *options.ast = to_string(*unit, ctx);
  ssa::Module module;
  if (unit && options.needs_il) lower_to_ssa(ctx, *unit, module);

  DriverResult result;
  if (options.needs_il && !ctx.has_errors()) result = compile_module(ctx.sources(), module, options);
  result.diagnostics.merge(ctx.diagnostics());
  result.context->sources() = ctx.sources();
  return result;
}

} // namespace pepp::tc::c
