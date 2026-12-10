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

#pragma once

#include <CLI11.hpp>
#include <string>
#include <vector>
#include "../shared.hpp"
#include "../task.hpp"
#include "core/langs/c/context.hpp"

class CppTask : public Task {
public:
  struct Options {
    std::string input_file;
    std::string output_file = "-";
    std::string march = "rv32";
    std::string std_name = "c17";
    std::vector<std::string> include_dirs;
    std::vector<std::string> quote_dirs;
    std::vector<std::string> system_dirs;
    std::vector<std::string> defines;
    std::vector<std::string> undefines;
    bool suppress_line_markers = false;
  };

  explicit CppTask(Options opts, QObject *parent = nullptr);
  void run() override;

private:
  Options _opts;
};

void registerCpp(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags);
