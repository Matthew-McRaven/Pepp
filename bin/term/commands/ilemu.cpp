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
#include <deque>
#include <iostream>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "frontend.hpp"

using namespace pepp::tc;

namespace {

// Parses the file into the module. On failure, prints an error and returns false.
bool read_module(ssa::Module &module, support::SourceFileTable &sources, const std::string &input_file,
                 std::string_view march) {
  const auto text = term::read_text(input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << input_file << "'\n";
    return false;
  }
  return term::parse_il(module, sources, *text, input_file, march);
}

} // namespace

IlEmuTask::IlEmuTask(Options opts) : _opts(std::move(opts)) {}

int IlEmuTask::run() {
  ssa::Module module;
  support::SourceFileTable sources;
  if (!read_module(module, sources, _opts.input_file, _opts.march)) return 1;
  // A deque keeps each module's address stable as it grows.
  std::deque<ssa::Module> extra_modules;
  std::vector<const ssa::Module *> modules{&module};
  const auto main_target = data_layout_name(module.layout);
  for (const auto &file : _opts.extra_modules) {
    ssa::Module &extra = extra_modules.emplace_back();
    // A file without a target takes the input file's layout.
    extra.layout = module.layout;
    if (!read_module(extra, sources, file, _opts.march)) return 1;
    else if (const auto target = data_layout_name(extra.layout); target != main_target) {
      std::cerr << file << ": error: targets " << target << ", but " << _opts.input_file << " targets " << main_target
                << '\n';
      return 1;
    }
    modules.push_back(&extra);
  }

  const auto result = ssa::run(modules, _opts.entry);
  if (!result) {
    std::cerr << _opts.input_file << ": error: " << ssa::to_string(result.error()) << '\n';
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
  cmd->add_option("--extra-module", opts.extra_modules,
                  "Another SSA IL file to load and link with the first. Repeatable")
      ->option_text("<file>")
      ->allow_extra_args(false);
  cmd->add_flag("--print-steps", opts.print_steps, "Print the number of executed instructions and jumps to stderr");

  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<IlEmuTask>(opts); };
  });
}
