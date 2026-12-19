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

// Command that reprints an SSA IL file in the printer's form.
class IlTask : public Task {
public:
  struct Options {
    std::string input_file;
    std::string output_file = "-";
    // Empty without -march.
    std::string march;
    // If true, run promote() on each function before printing, ahead of build_ssa().
    bool promote = false;
    // If true, run build_ssa() and then verify_ssa() on each function before printing.
    bool build_ssa = false;
  };

  explicit IlTask(Options opts, QObject *parent = nullptr);
  void run() override;

private:
  Options _opts;
};

void registerIl(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags);
