/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include <CLI11.hpp>
#ifdef PEPP_BUILD_GUI
#include <QCoreApplication>
#endif
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <memory>
#include <spdlog/sinks/stdout_sinks.h>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <vector>
#include "./shared.hpp"
#include "./task.hpp"
#include "commands/about.hpp"
#include "commands/asm.hpp"
#include "commands/binutils/addr2line.hpp"
#include "commands/binutils/ar.hpp"
#include "commands/binutils/ardump.hpp"
#include "commands/binutils/as.hpp"
#include "commands/binutils/emu.hpp"
#include "commands/binutils/ld.hpp"
#include "commands/binutils/readelf.hpp"
#include "commands/cc.hpp"
#include "commands/cpp.hpp"
#include "commands/dumpbooks.hpp"
#include "commands/dumptex.hpp"
#include "commands/frontend.hpp"
#include "commands/get.hpp"
#include "commands/il.hpp"
#include "commands/ilemu.hpp"
#include "commands/interactive.hpp"
#include "commands/license.hpp"
#include "commands/ls.hpp"
#include "commands/microasm.hpp"
#include "commands/pass_diff.hpp"
#include "commands/repro.hpp"
#ifdef PEPP_BUILD_GUI
#include "commands/get-qrc.hpp"
#include "commands/ls-imgfmt.hpp"
#include "commands/ls-qrc.hpp"
#include "commands/microrun.hpp"
#include "commands/run.hpp"
#include "commands/rvemu.hpp"
#include "commands/throughput.hpp"
#endif

int main(int argc, char **argv) {
  // Set up some useful loggers
  auto sink = std::make_shared<spdlog::sinks::stdout_sink_mt>();
  auto create = [&](const char *name) {
    auto logger = std::make_shared<spdlog::logger>(name, sink);
    spdlog::register_logger(logger);
    return logger;
  };
  auto logger_debugger = create("debugger");
  auto logger_stack_debugger = create("debugger::stack");
  logger_debugger->set_level(spdlog::level::warn);
#if defined(SPDLOG_ACTIVE_LEVEL)
  spdlog::set_level((spdlog::level::level_enum)SPDLOG_ACTIVE_LEVEL);
#endif

  // Get the name of the executable, and see if it ends in term.
  // If so, we should present terminal help on being called with no args.
  const std::string name_as_stdstr = std::filesystem::path(argv[0]).stem().string();
  std::string lower_name = name_as_stdstr;
  std::ranges::transform(lower_name, lower_name.begin(),
                         [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  const bool is_pepp_term = lower_name.ends_with("term");
  CLI::App app{"Pepp", "pepp"};
  app.set_help_flag("-h,--help", "Display this help message and exit.");
  // Match one command, so that later arguments can be file names such as il.
  app.require_subcommand(0, 1);

  auto shared_flags = detail::SharedFlags{.kind = detail::SharedFlags::Kind::DEFAULT};
  auto ed = app.add_option("-e,--edition", shared_flags.edValue,
                           "Which edition of Computer Systems to target. "
                           "Possible values are 4, 5, and 6.")
                ->default_val(6)
                ->check(CLI::Bound(4, 6));
  task_factory_t task = nullptr;

  registerLicense(app, task, shared_flags);
  registerAbout(app, task, shared_flags);

  registerList(app, task, shared_flags);
  registerGet(app, task, shared_flags);

  registerAsm(app, task, shared_flags);
  registerCc(app, task, shared_flags);
  registerCpp(app, task, shared_flags);
  registerIl(app, task, shared_flags);
  registerIlEmu(app, task, shared_flags);
  registerPassDiff(app, task, shared_flags);
  registerRepro(app, task, shared_flags);
  registerMicroAsm(app, task, shared_flags);
  // binutils-like programs
  registerAddr2Line(app, task, shared_flags);
  registerAr(app, task, shared_flags);
  registerArDump(app, task, shared_flags);
  registerAs(app, task, shared_flags);
  registerLd(app, task, shared_flags);
  registerReadelf(app, task, shared_flags);
  registerEmu(app, task, shared_flags);

  // Hidden commands
  registerDumpBooks(app, task, shared_flags);
  registerDumpTex(app, task, shared_flags);
  registerInteractive(app, task, shared_flags);

#ifdef PEPP_BUILD_GUI
  registerListQRC(app, task, shared_flags);
  registerGetQRC(app, task, shared_flags);
  registerListImageFormats(app, task, shared_flags);
  registerRun(app, task, shared_flags);
  registerMicroRun(app, task, shared_flags);
  // qemu-like programs
  register_rvemu(app, task, shared_flags);
  // Hidden commands
  registerThroughput(app, task, shared_flags);
#endif

  auto modified_args = std::vector<const char *>();
  for (int it = 0; it < argc; ++it) modified_args.push_back(argv[it]);
  // If being called via symlink, use the symlink name as the command name
  if (!is_pepp_term) modified_args.insert(modified_args.cbegin() + 1, name_as_stdstr.c_str());
  dash_ar_keys(modified_args);
  term::replace_gcc_options(modified_args);

  try {
    app.parse(modified_args.size(), modified_args.data());
    // If no subcommand was selected (and task is therfore nullptr), we must exit before someone tries to use task.
    if (task == nullptr) throw CLI::CallForHelp();
  } catch (const CLI::CallForHelp &e) {
    std::cout << app.help() << std::endl;
    return 0;
  } catch (const CLI::ParseError &e) {
    std::cerr << e.what() << std::endl;
    std::cout << app.help() << std::endl;
    return 1;
  }

#ifdef PEPP_BUILD_GUI
  QCoreApplication qt_app(argc, argv);
#endif
  // A std::logic_error marks a broken invariant, so let it abort the process.
  try {
    auto taskInstance = task();
    return taskInstance->run();
  } catch (const std::runtime_error &e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
