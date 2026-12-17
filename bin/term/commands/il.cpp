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
#include <span>
#include <stdexcept>
#include <utility>
#include "core/compile/ssa/transforms/build_ssa.hpp"
#include "core/compile/ssa/transforms/promote.hpp"
#include "core/compile/ssa/verifier.hpp"
#include "core/langs/ssa/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "fmt/format.h"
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
  const auto file = sources.find_or_add(_opts.input_file);
  ssa::parse(diagnostics, module, sources, *text, file);
  term::print_diagnostics(diagnostics, sources);
  if (diagnostics.count(Severity::Error) > 0) return emit finished(1);
  // parse() overwrites the -march layout with the file's target, so a changed name means that the two disagree.
  if (march_layout && c::data_layout_name(module.layout) != c::data_layout_name(*march_layout)) {
    std::cerr << "error: -march " << _opts.march << " disagrees with the file's target "
              << c::data_layout_name(module.layout) << '\n';
    return emit finished(1);
  }

  if (_opts.promote || _opts.build_ssa) {
    // parse() discards the positions in the IL text, so prefix each message with the function and block.
    DiagnosticTable errors;
    const auto report = [&](const ssa::Function &fn, std::span<const ssa::VerifierError> fn_errors) {
      for (const ssa::VerifierError &error : fn_errors) {
        const ssa::Block *block = ssa::block_of(error.subject);
        if (!block) throw std::logic_error("IlTask::run: the error's subject has no block");
        errors.add_message(support::SourceLocation{file, {}},
                           fmt::format("@{} ^{}: {}", module.names.text(fn.name), module.names.text(block->name),
                                       ssa::to_string(error.code, error.argument)),
                           Severity::Error);
      }
    };
    for (const auto &fn : module.functions) {
      // promote() can leave several definitions of one temporary, so run it before build_ssa().
      if (_opts.promote) report(*fn, ssa::promote(*fn, module));
      if (_opts.build_ssa) {
        ssa::build_ssa(*fn);
        report(*fn, ssa::verify_ssa(*fn, module));
      }
    }
    term::print_diagnostics(errors, sources);
    if (errors.count(Severity::Error) > 0) return emit finished(1);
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
  cmd->add_flag("--promote", opts.promote, "Turn stack slots into temporaries before printing");
  cmd->add_flag("--build-ssa", opts.build_ssa, "Rewrite each function into SSA form and check it before printing");

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&](QObject *parent) { return new IlTask(opts, parent); };
  });
}
