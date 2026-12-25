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

#include "ilemu.hpp"
#include <iostream>
#include <utility>
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "frontend.hpp"

IlEmuTask::IlEmuTask(Options opts) : _opts(std::move(opts)) {}

int IlEmuTask::run() {
  using namespace pepp::tc;
  const auto text = term::read_text(_opts.input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << _opts.input_file << "'\n";
    return 1;
  }
  ssa::Module module;
  support::SourceFileTable sources;
  if (!term::parse_il(module, sources, *text, _opts.input_file, _opts.march)) return 1;

  const auto result = ssa::run(module, _opts.entry);
  if (!result) {
    std::cerr << _opts.input_file << ": error: " << ssa::to_string(result.error(), module) << '\n';
    return 1;
  }
  if (result->value) std::cout << *result->value << '\n';
  if (_opts.print_steps) std::cerr << "steps: " << result->steps << '\n';
  return 0;
}

void registerIlEmu(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static IlEmuTask::Options opts;
  static auto *cmd = app.add_subcommand("ilemu", "Run a function of an SSA IL file and print the result, if any");
  cmd->allow_non_standard_option_names();

  cmd->add_option("file", opts.input_file, "SSA IL source file")->required();
  cmd->add_option("-march", opts.march, "Architecture (rv32 or pep10). Must match a target declared by the file")
      ->option_text("<arch>");
  cmd->add_option("--entry", opts.entry, "The function to run")->capture_default_str()->type_name("<name>");
  cmd->add_flag("--print-steps", opts.print_steps, "Print the number of executed instructions and jumps to stderr");

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<IlEmuTask>(opts); };
  });
}
