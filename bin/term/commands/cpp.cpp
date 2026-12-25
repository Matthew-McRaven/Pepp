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

#include "cpp.hpp"
#include <utility>
#include "frontend.hpp"

CppTask::CppTask(Options opts) : _opts(std::move(opts)) {}

int CppTask::run() {
  const auto layout = term::parse_march(_opts.march);
  if (!layout) return 1;
  const auto compile_options = _opts.preprocessor.compile_options();
  if (!compile_options) return 1;
  return term::preprocess_file(*layout, *compile_options, _opts.preprocessor, _opts.input_file, _opts.output_file) ? 0
                                                                                                                   : 1;
}

void registerCpp(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static CppTask::Options opts;
  static auto *cmd = app.add_subcommand("cpp", "Preprocess a C source file");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "C source file to preprocess ('-' for stdin)")->required();
  cmd->add_option("-o,--output", opts.output_file, "Output file name ('-' for stdout)")
      ->default_val("-")
      ->option_text("<file>");
  cmd->add_option("-march", opts.march, "Target architecture (rv32 or pep10)")
      ->default_val("pep10")
      ->option_text("<arch>");
  term::add_preprocessor_options(*cmd, opts.preprocessor);

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<CppTask>(opts); };
  });
}
