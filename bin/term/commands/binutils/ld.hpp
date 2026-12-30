/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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

// Help text derived from the contents of `man ld`

#pragma once
#include <CLI11.hpp>
#include <filesystem>
#include <fmt/format.h>
#include <string>
#include <string_view>
#include <vector>
#include "../../shared.hpp"
#include "../../task.hpp"
#include "core/link/link_options.hpp"

class LdTask : public Task {
public:
  LdTask(pepp::link::LinkOptions &options);
  int run() override;

private:
  pepp::link::LinkOptions &_options;
};

void registerLd(auto &app, task_factory_t &task, detail::SharedFlags &flags) {
  static pepp::link::LinkOptions options;
  static CLI::App *ld = app.add_subcommand("ld", "Link object files and archives.")->alias("pld");
  ld->add_option_function<std::string>(
        "-o,--output", [](const std::string &path) { options.output = path; }, "Set output file name")
      ->option_text("FILE");
  ld->add_option_function<std::string>(
        "--Map", [](const std::string &path) { options.map = path; }, "Write a link map to FILE")
      ->option_text("FILE");
  ld->add_option("-e,--entry", options.entry, "Set start address")->option_text("ADDRESS");
  ld->add_option("-m", options.emulation, "Set emulation")->option_text("EMULATION");
  ld->add_flag("--noinhibit-exec", options.noinhibit_exec, "Create an output file even if errors occur");
  ld->add_option_function<std::vector<std::string>>(
      "--section-start",
      [](const std::vector<std::string> &args) {
        for (const auto &arg : args)
          if (auto parsed = pepp::link::parse_section_start(arg)) options.section_start.push_back(std::move(*parsed));
          else throw CLI::ValidationError("--section-start", arg + " is not name=address");
      },
      "Set address of named section")
      ->option_text("SECTION=ADDRESS")
      // One argument per use, so that repeatable options do not consume the input files after them.
      ->allow_extra_args(false);
  ld->add_option_function<std::vector<std::string>>(
        "-z",
        [](const std::vector<std::string> &keywords) {
          static constexpr std::string_view prefix = "max-page-size=";
          for (const auto &keyword : keywords)
            if (!keyword.starts_with(prefix)) fmt::print(stderr, "ld: warning: -z {} ignored\n", keyword);
            else if (const auto value = keyword.substr(prefix.size());
                     const auto size = pepp::link::parse_max_page_size(value))
              options.max_page_size = *size;
            else throw CLI::ValidationError("-z", fmt::format("invalid maximum page size `{}'", value));
        },
        "Set the maximum page size to SIZE, or to the target's default if SIZE is 0. Ignore other keywords")
      ->option_text("max-page-size=SIZE")
      ->allow_extra_args(false);
  ld->add_option("--exclude-libs", options.exclude_libs, "Exclude libraries from automatic export")
      ->option_text("lib,lib,...")
      ->delimiter(',')
      ->allow_extra_args(false);
  ld->add_option_function<std::string>(
        "--retain-symbols-file",
        [](const std::string &path) {
          options.retain_symbols = pepp::link::read_symbol_list(path);
          if (!options.retain_symbols) throw CLI::ValidationError("--retain-symbols-file", path + ": cannot read file");
        },
        "Keep only symbols listed in FILE")
      ->option_text("FILE");
  // Trigger each option as it is parsed, so that -R files and -l libraries keep their order among the inputs.
  const auto input = [](bool just_symbols, std::string prefix = {}) {
    return [just_symbols, prefix](const std::vector<std::string> &paths) {
      for (const auto &path : paths)
        options.inputs.push_back({.source = std::filesystem::path(prefix + path), .just_symbols = just_symbols});
    };
  };
  ld->add_option_function<std::vector<std::string>>(
      "-T,--script",
      [](const std::vector<std::string> &paths) {
        for (const auto &path : paths)
          options.inputs.push_back({.source = pepp::link::LinkInput::Script{std::filesystem::path(path)}});
      },
      "Read linker script")
      ->option_text("FILE")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  ld->add_option_function<std::vector<std::string>>("-R,--just-symbols", input(true), "Just link symbols")
      ->option_text("FILE")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  ld->add_option("-L,--library-path", options.library_path, "Add DIRECTORY to library search path")
      ->option_text("DIRECTORY")
      ->allow_extra_args(false);
  ld->add_option_function<std::vector<std::string>>("-l,--library", input(false, "-l"), "Search for library LIBNAME")
      ->option_text("LIBNAME")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  ld->add_option_function<std::vector<std::string>>("files", input(false), "Input object files and archives")
      ->option_text("file...")
      ->trigger_on_parse();
  ld->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<LdTask>(options); };
  });
}
