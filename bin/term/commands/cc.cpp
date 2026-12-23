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
#include "cc.hpp"
#include <exception>
#include <expected>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/pep10/lower_module.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/pass.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/c/parse/parser.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/ssa/printer.hpp"
#include "frontend.hpp"

namespace {

using namespace pepp::tc;
using namespace pepp::tc::c;

std::optional<CStd> parse_std(std::string_view name) {
  if (name == "c89" || name == "c90") return CStd::C89;
  if (name == "c99") return CStd::C99;
  if (name == "c11") return CStd::C11;
  if (name == "c17" || name == "c18") return CStd::C17;
  if (name == "c23") return CStd::C23;
  return std::nullopt;
}

// Returns the Pep/10 assembly of the module.
std::string assembly_of(const ssa::Module &module, std::size_t max_assignments) {
  AsmbContext asm_ctx;
  Streamer<PepInstruction> streamer{asm_ctx};
  backend::pep10::lower_module(module, streamer, max_assignments);
  return fmt::format("{}\n", fmt::join(format_source(pep::pep10::dialect(), asm_ctx.lines()), "\n"));
}

} // namespace

CcTask::CcTask(Options opts) : _opts(std::move(opts)) {}

int CcTask::run() {
  if (_opts.input_file != "-" &&
      !term::check_reproducer_destination(_opts.pass_options.reproducer_file, _opts.input_file))
    return 1;
  const auto layout = term::parse_march(_opts.march);
  if (!layout) return 1;

  const auto cstd = parse_std(_opts.std_name);
  if (!cstd) {
    std::cerr << "error: unsupported C standard '" << _opts.std_name << "' (expected c89, c99, c11, c17, or c23)\n";
    return 1;
  }

  const auto &pass_options = _opts.pass_options;
  // The backend needs legalized IL in TAC form, so the limit skips neither the legalization of a derived list nor
  // codegen preparation for assembly.
  std::vector<Pass> optional_passes = pass_options.passes;
  std::vector<Pass> required_passes;
  if (optional_passes.empty()) {
    optional_passes = ssa::optimization_passes(pass_options.level.value_or(ssa::OptimizationLevel::O0));
    required_passes = ssa::legalization_passes(*layout);
  }
  if (!_opts.asm_file.empty()) {
    const std::vector<Pass> prepare = ssa::codegen_prepare_passes(*layout);
    required_passes.insert(required_passes.end(), prepare.begin(), prepare.end());
  }
  const auto passes = term::limit_passes(optional_passes, required_passes, pass_options);
  if (pass_options.print_pipeline) {
    term::print_pass_list(passes);
    return 0;
  }

  CompileOptions compile_opts;
  compile_opts.std = *cstd;
  for (const auto &dir : _opts.include_dirs) compile_opts.include_dirs.push_back({dir});

  CompileContext ctx(*layout, std::move(compile_opts));
  ctx.vfs().set_fallback(term::read_text);

  Preprocessor pp(ctx);
  for (const auto &def : _opts.defines) pp.define_cli(def);

  std::expected<void, PPError> opened;
  if (_opts.input_file == "-") {
    std::string stdin_text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
    opened = pp.open_string("<stdin>", std::move(stdin_text));
  } else {
    opened = pp.open_file(_opts.input_file);
  }

  ssa::Module module;
  if (!opened) {
    report_error(ctx, opened.error());
  } else {
    const auto unit = Parser(ctx, pp).parse_translation_unit();
    if (!ctx.has_errors()) lower_to_ssa(ctx, unit, module);
  }

  term::print_diagnostics(ctx.diagnostics(), ctx.sources());
  if (ctx.has_errors()) return 1;

  if (!_opts.asm_file.empty() && _opts.march != "pep10") {
    std::cerr << "error: assembly output supports only -march pep10\n";
    return 1;
  }

  const bool default_il = _opts.il_file.empty() && _opts.asm_file.empty() && pass_options.log_file != "-";
  const std::string il_file = default_il ? "-" : _opts.il_file;
  if (!term::check_log_destination(pass_options.log_file, il_file) ||
      !term::check_log_destination(pass_options.log_file, _opts.asm_file))
    return 1;

  const auto snapshots = pass_options.snapshots();
  ssa::PassContext context(ctx.sources(), pass_options.remarks);
  observe::PassLog log;
  std::string il;
  std::string assembly;
  try {
    term::run_pass_pipeline(module, passes, log, context, pass_options, snapshots);
    if (!il_file.empty()) il = ssa::to_string(module, ctx.sources());
    if (!_opts.asm_file.empty()) assembly = assembly_of(module, _opts.max_assignments);
  } catch (const std::exception &error) {
    std::cerr << "error: " << error.what() << '\n';
    return 1;
  }

  if (!term::write_pass_reports(log, pass_options, snapshots)) return 1;
  if (!il_file.empty() && !term::write_output(il_file, il)) return 1;
  if (!_opts.asm_file.empty() && !term::write_output(_opts.asm_file, assembly)) return 1;
  return 0;
}

void registerCc(CLI::App &app, task_factory_t &task, ::detail::SharedFlags &flags) {
  static CcTask::Options opts;
  static auto *cmd = app.add_subcommand("cc", "Compile a C source file to SSA IL or Pep/10 assembly");
  cmd->alias("pcc");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "C source file to compile ('-' for stdin)")->required();
  cmd->add_option("-o,--output,--emit-il", opts.il_file, "Write SSA IL to the file ('-' for stdout, the default)")
      ->option_text("<file>");
  cmd->add_option("-S,--emit-asm", opts.asm_file, "Write Pep/10 assembly to the file ('-' for stdout)")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march, "Target architecture (rv32 or pep10)")
      ->default_val("pep10")
      ->option_text("<arch>");
  cmd->add_option("-std", opts.std_name, "C language standard (c89, c99, c11, c17, c23)")
      ->default_val("c23")
      ->option_text("<std>");
  cmd->add_option("-I", opts.include_dirs, "Add directory to include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  cmd->add_option("-D", opts.defines, "Define a macro (NAME or NAME=VALUE)")
      ->option_text("<macro>")
      ->allow_extra_args(false);
  cmd->add_option("--max-allocs-per-node", opts.max_assignments,
                  "Limit the register assignments kept at each node of the tree decomposition (with -S)")
      ->capture_default_str()
      ->option_text("<count>");
  term::add_pass_options(*cmd, opts.pass_options);

  cmd->callback([&]() {
    flags.kind = ::detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<CcTask>(opts); };
  });
}
