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
#include "repro.hpp"
#include <algorithm>
#include <exception>
#include <fmt/format.h>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "il.hpp"
#include "repro_archive.hpp"

namespace {

int replay_il(const term::ReproArchive &archive) {
  IlTask::Options options;
  CLI::App command{"Replay the archived IL pipeline", "pepp-term il"};
  command.set_help_flag("");
  command.add_option("file", options.input_file)->required();
  term::add_pass_list_option(command, options.pass_options.passes);
  command.add_flag("--verify-analyses", options.pass_options.verify_analyses);

  // CLI11 takes arguments in reverse order in its vector overload.
  std::vector<std::string> arguments(archive.argv.begin() + 2, archive.argv.end());
  std::ranges::reverse(arguments);
  command.parse(std::move(arguments));
  const auto input = archive.files.find(options.input_file);
  if (input == archive.files.end())
    throw std::runtime_error(fmt::format("reproducer has no input member '{}'", options.input_file));
  return IlTask(std::move(options)).run_source(input->second);
}

class ReproTask : public Task {
public:
  explicit ReproTask(std::string path) : _path(std::move(path)) {}
  int run() override;

private:
  std::string _path;
};

int ReproTask::run() {
  try {
    const auto archive = term::read_repro_archive(_path);
    if (archive.argv.size() < 2 || archive.argv[0] != "pepp-term")
      throw std::runtime_error("reproducer command must begin with pepp-term and a subcommand");
    if (archive.argv[1] == "il") return replay_il(archive);
    throw std::runtime_error(fmt::format("unsupported reproducer subcommand '{}'", archive.argv[1]));
  } catch (const std::exception &error) {
    std::cerr << fmt::format("error: cannot replay '{}': {}\n", _path, error.what());
    return 1;
  }
}

} // namespace

void registerRepro(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static std::string path;
  auto *cmd = app.add_subcommand("repro", "Replay a command from a Pepp reproducer archive");
  cmd->add_option("archive", path, "Reproducer tar.zst file")->required();
  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<ReproTask>(path); };
  });
}
