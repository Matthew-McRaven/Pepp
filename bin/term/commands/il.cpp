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
#include "il.hpp"
#include <exception>
#include <iostream>
#include <optional>
#include <utility>
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/langs/ssa/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "frontend.hpp"

IlTask::IlTask(Options opts) : _opts(std::move(opts)) {}

int IlTask::run() {
  if (_opts.pass_options.print_pipeline) {
    term::print_pass_list(passes());
    return 0;
  }
  if (!term::check_reproducer_destination(_opts.pass_options.reproducer_file, _opts.input_file)) return 1;
  const auto text = term::read_text(_opts.input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << _opts.input_file << "'\n";
    return 1;
  }
  return run_source(*text);
}

std::vector<pepp::tc::Pass> IlTask::passes() const {
  // -O selects only optimization passes, so il applies no target legalization with it.
  const auto &options = _opts.pass_options;
  return term::limit_passes(options.level ? pepp::tc::ssa::optimization_passes(*options.level) : options.passes, {},
                            options);
}

int IlTask::run_source(std::string_view text) {
  using namespace pepp::tc;

  const auto &pass_options = _opts.pass_options;
  const std::string output_file = _opts.output_file.empty() && pass_options.log_file != "-" ? "-" : _opts.output_file;
  if (!term::check_log_destination(pass_options.log_file, output_file)) return 1;

  ssa::Module module;
  std::optional<c::DataLayout> march_layout;
  if (!_opts.march.empty()) {
    march_layout = term::parse_march(_opts.march);
    if (!march_layout) return 1;
    module.layout = *march_layout;
  }

  DiagnosticTable diagnostics;
  support::SourceFileTable sources;
  const auto file = sources.find_or_add(_opts.input_file);
  ssa::parse(diagnostics, module, sources, text, file);
  term::print_diagnostics(diagnostics, sources);
  if (diagnostics.count(Severity::Error) > 0) return 1;
  // parse() overwrites the -march layout with the file's target, so a changed name means that the two disagree.
  if (march_layout && c::data_layout_name(module.layout) != c::data_layout_name(*march_layout)) {
    std::cerr << "error: -march " << _opts.march << " disagrees with the file's target "
              << c::data_layout_name(module.layout) << '\n';
    return 1;
  }

  const auto snapshots = pass_options.snapshots();
  ssa::PassContext context(sources, pass_options.remarks);
  observe::PassLog log;
  try {
    term::run_pass_pipeline(module, passes(), log, context, pass_options, snapshots);
  } catch (const std::exception &error) {
    std::cerr << _opts.input_file << ": error: " << error.what() << '\n';
    return 1;
  }

  if (!term::write_pass_reports(log, pass_options, snapshots)) return 1;
  if (!output_file.empty() && !term::write_output(output_file, ssa::to_string(module, sources))) return 1;
  return 0;
}

void registerIl(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static IlTask::Options opts;
  static auto *cmd = app.add_subcommand("il", "Parse and reprint an SSA IL file");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "SSA IL source file")->required();
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout, the default)")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march, "Architecture (rv32 or pep10) for a file that declares no target")
      ->option_text("<arch>");
  term::add_pass_options(*cmd, opts.pass_options);

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<IlTask>(opts); };
  });
}
