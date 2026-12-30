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
#include <string_view>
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
#include "commands/interactive.hpp"
#include "commands/license.hpp"
#include "commands/ls.hpp"
#include "commands/microasm.hpp"
#include "commands/tac.hpp"
#include "commands/tacemu.hpp"
#ifdef PEPP_BUILD_GUI
#include "commands/get-qrc.hpp"
#include "commands/ls-imgfmt.hpp"
#include "commands/ls-qrc.hpp"
#include "commands/microrun.hpp"
#include "commands/run.hpp"
#include "commands/rvemu.hpp"
#include "commands/throughput.hpp"
#endif

namespace {
struct Subcommand {
  std::string_view name;
  void (*add_to)(CLI::App &, task_factory_t &, detail::SharedFlags &);
};

// In the order of --help, which omits each subcommand in the group "".
constexpr Subcommand subcommands[] = {
    {"license", registerLicense},
    {"about", registerAbout},
    {"ls", registerList},
    {"get", registerGet},
    {"asm", registerAsm},
    {"cc", registerCc},
    {"cpp", registerCpp},
    {"tac", registerTAC},
    {"tacemu", registerTACEmu},
    {"microasm", registerMicroAsm},
    // binutils-like programs
    {"addr2line", registerAddr2Line},
    {"ar", registerAr},
    {"ardump", registerArDump},
    {"as", registerAs},
    {"ld", registerLd},
    {"readelf", registerReadelf},
    {"emu", registerEmu},
    {"books", registerDumpBooks},
    {"tex", registerDumpTex},
    {"cfg", registerInteractive},
#ifdef PEPP_BUILD_GUI
    {"ls-qrc", registerListQRC},
    {"get-qrc", registerGetQRC},
    {"ls-imgfmt", registerListImageFormats},
    {"run", registerRun},
    {"microrun", registerMicroRun},
    // qemu-like programs
    {"rvemu", register_rvemu},
    {"mit", registerThroughput},
#endif
};

// Registers only a subcommand in the table, since registering all takes up to a quarter of a sanitizer build's start.
void register_subcommands(std::string_view name, CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  const auto found = std::ranges::find(subcommands, name, &Subcommand::name);
  if (found != std::ranges::end(subcommands)) found->add_to(app, task, flags);
  else
    for (const auto &subcommand : subcommands) subcommand.add_to(app, task, flags);
}
} // namespace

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
  // Match one command, so that later arguments can be file names such as tac.
  app.require_subcommand(0, 1);

  auto shared_flags = detail::SharedFlags{.kind = detail::SharedFlags::Kind::DEFAULT};
  auto ed = app.add_option("-e,--edition", shared_flags.edValue,
                           "Which edition of Computer Systems to target. "
                           "Possible values are 4, 5, and 6.")
                ->default_val(6)
                ->check(CLI::Bound(4, 6));
  task_factory_t task = nullptr;

  auto modified_args = std::vector<const char *>();
  for (int it = 0; it < argc; ++it) modified_args.push_back(argv[it]);
  // If being called via symlink, use the symlink name as the command name
  if (!is_pepp_term) modified_args.insert(modified_args.cbegin() + 1, name_as_stdstr.c_str());
  register_subcommands(modified_args.size() > 1 ? modified_args[1] : "", app, task, shared_flags);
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
