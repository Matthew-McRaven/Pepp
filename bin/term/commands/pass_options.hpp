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

#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ssa/pass_manager.hpp"

namespace CLI {
class App;
}

namespace term {

struct PassOptions {
  std::vector<pepp::tc::Pass> passes;
  std::vector<pepp::tc::Pass> after;
  std::vector<std::string> functions;
  std::string log_file;
  pepp::tc::ssa::PassCaptureMode capture = pepp::tc::ssa::PassCaptureMode::None;
  bool stats = false;
  bool time_passes = false;

  pepp::tc::ssa::PassSnapshotOptions snapshots(const pepp::tc::support::SourceFileTable &sources) const;
};

void add_pass_options(CLI::App &command, PassOptions &options);
bool check_log_destination(std::string_view log_file, std::string_view output_file);
bool write_pass_reports(const pepp::tc::observe::PassLog &log, const PassOptions &options,
                        const pepp::tc::ssa::PassSnapshotOptions &snapshots);

} // namespace term
