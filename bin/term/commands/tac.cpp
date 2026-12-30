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
#include "tac.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <iterator>
#include <utility>
#include <vector>
#include "core/compile/ir_tac/pass_manager.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "core/langs/tac/printer.hpp"
#include "frontend.hpp"

TACTask::TACTask(Options opts) : _opts(std::move(opts)) {}

int TACTask::run() {
  using namespace pepp::tc;

  if (_opts.pass_options.print_pipeline) {
    term::print_pass_list(passes());
    return 0;
  }
  const auto &pass_options = _opts.pass_options;
  const std::string output_file = _opts.output_file.empty() && pass_options.log_file != "-" ? "-" : _opts.output_file;
  if (!term::check_log_destination(pass_options.log_file, output_file)) return 1;

  tac::Module module;
  support::SourceFileTable sources;
  if (!term::parse_tac(module, sources, _opts.input_file, _opts.march)) return 1;

  const auto print_ir = pass_options.print_ir_options();
  tac::PassContext context(sources, pass_options.remarks);
  remarks::PassLog log;
  std::string command = "pepp-term tac";
  if (!_opts.march.empty()) command += " -march " + _opts.march;
  command += " " + _opts.input_file;
  // The passes of a level need SSA form.
  std::vector<Pass> selected = pass_options.level ? tac::ssa_repair_passes(module.form) : std::vector<Pass>{};
  std::ranges::copy(passes(), std::back_inserter(selected));
  try {
    term::run_pass_pipeline(module, selected, log, context, pass_options, print_ir, command);
  } catch (const std::exception &error) {
    std::cerr << _opts.input_file << ": error: " << error.what() << '\n';
    return 1;
  }

  if (!term::write_pass_reports(log, pass_options, print_ir)) return 1;
  if (!output_file.empty() && !term::write_output(output_file, tac::to_string(module, sources))) return 1;
  return 0;
}

std::vector<pepp::tc::Pass> TACTask::passes() const {
  // -O selects only optimization passes, so tac applies no target legalization with it.
  const auto &options = _opts.pass_options;
  return term::limit_passes(options.level ? pepp::tc::tac::optimization_passes(*options.level) : options.passes,
                            options);
}

void registerTAC(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static TACTask::Options opts;
  static auto *cmd = app.add_subcommand("tac", "Run passes over an IL file and print the result");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "IL source file")->required();
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout, the default)")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march,
                  "Target architecture (pep10, rv32 or rv32i). Must match a target declared by the file")
      ->option_text("<arch>");
  term::add_pass_options(*cmd, opts.pass_options);

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<TACTask>(opts); };
  });
}
