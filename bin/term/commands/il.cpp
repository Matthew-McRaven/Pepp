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
#include <iostream>
#include <optional>
#include <utility>
#include "core/compile/ssa/parser.hpp"
#include "core/compile/ssa/printer.hpp"
#include "frontend.hpp"

IlTask::IlTask(Options opts, QObject *parent) : Task(parent), _opts(std::move(opts)) {}

void IlTask::run() {
  using namespace pepp::tc;

  ssa::Module module;
  std::optional<c::DataLayout> march_layout;
  if (!_opts.march.empty()) {
    march_layout = term::parse_march(_opts.march);
    if (!march_layout) return emit finished(1);
    module.layout = *march_layout;
  }

  const auto text = term::read_text(_opts.input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << _opts.input_file << "'\n";
    return emit finished(1);
  }

  DiagnosticTable diagnostics;
  support::SourceFileTable sources;
  ssa::parse(diagnostics, module, sources, *text, sources.find_or_add(_opts.input_file));
  term::print_diagnostics(diagnostics, sources);
  if (diagnostics.count(Severity::Error) > 0) return emit finished(1);
  // parse() overwrites the -march layout with the file's target, so a changed name means that the two disagree.
  if (march_layout && c::data_layout_name(module.layout) != c::data_layout_name(*march_layout)) {
    std::cerr << "error: -march " << _opts.march << " disagrees with the file's target "
              << c::data_layout_name(module.layout) << '\n';
    return emit finished(1);
  }

  if (!term::write_output(_opts.output_file, ssa::to_string(module, sources))) return emit finished(1);
  return emit finished(0);
}

void registerIl(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static IlTask::Options opts;
  static auto *cmd = app.add_subcommand("il", "Parse and reprint an SSA IL file");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "SSA IL source file")->required();
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout)")
      ->default_val("-")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march, "Architecture (rv32 or pep10) for a file that declares no target")
      ->option_text("<arch>");

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&](QObject *parent) { return new IlTask(opts, parent); };
  });
}
