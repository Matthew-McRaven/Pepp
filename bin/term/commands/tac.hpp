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
#include "../shared.hpp"
#include "../task.hpp"
#include "pass_options.hpp"

// Command that runs passes over an SSA IL file and prints the result.
class TACTask : public Task {
public:
  struct Options {
    std::string input_file;
    std::string output_file;
    // Empty without -march.
    std::string march;
    term::PassOptions pass_options;
  };

  explicit TACTask(Options opts);
  int run() override;

private:
  std::vector<pepp::tc::Pass> passes() const;

  Options _opts;
};

void registerTAC(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags);
