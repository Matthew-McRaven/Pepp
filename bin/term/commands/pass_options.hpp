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

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_tac/pass_context.hpp"
#include "core/compile/ir_tac/pass_manager.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/ds/line_diff.hpp"

namespace CLI {
class App;
class Option;
} // namespace CLI

namespace term {

// The output format of a diff of two IL texts.
struct DiffFormat {
  bool side_by_side = false;
  int column_width = pepp::bts::LineDiff::default_column_width;
  // Unchanged lines shown before and after each change.
  u32 context = pepp::bts::LineDiff::default_context;

  // Returns an empty string if the texts have the same lines.
  std::string render(const pepp::bts::LineDiff &lines) const;
};

// The options shared by cc and tac.
struct PipelineOptions {
  std::optional<pepp::tc::tac::OptimizationLevel> level;
  pepp::tc::tac::OptBisect opt_bisect;
  bool print_pipeline = false;
  bool verify_each = false;
};

// Adds the options of tac that inspect and verify passes.
struct PassOptions : PipelineOptions {
  std::vector<pepp::tc::Pass> passes;
  std::vector<pepp::tc::Pass> after;
  std::vector<pepp::tc::Pass> remarks;
  std::vector<std::string> functions;
  std::string log_file;
  pepp::tc::tac::PrintIRMode print_ir_mode = pepp::tc::tac::PrintIRMode::None;
  DiffFormat diff_format;
  bool stats = false;
  bool time_passes = false;
  bool pass_summary = false;
  bool verify_determinism = false;
  bool verify_round_trip = false;

  pepp::tc::tac::PrintIROptions print_ir_options() const;
};

// Returns the -O option.
CLI::Option *add_pipeline_options(CLI::App &command, PipelineOptions &options);
void add_pass_options(CLI::App &command, PassOptions &options);
// If any flag selects passes, prints each pass to stderr with its 1-based index and whether it runs.
void print_pass_messages(std::span<const pepp::tc::Pass> passes, const PipelineOptions &options);
// Calls print_pass_messages(), then returns the passes selected by the options.
std::vector<pepp::tc::Pass> limit_passes(std::span<const pepp::tc::Pass> passes, const PipelineOptions &options);
// Prints the passes to stdout in the form accepted by --passes.
void print_pass_list(std::span<const pepp::tc::Pass> passes);
// Runs the passes. On failure, prints the command line with --passes and the verification flags appended.
void run_pass_pipeline(pepp::tc::tac::Module &module, std::span<const pepp::tc::Pass> passes,
                       pepp::tc::remarks::PassLog &log, pepp::tc::tac::PassContext &context, const PassOptions &options,
                       const pepp::tc::tac::PrintIROptions &print_ir, std::string_view command);
bool check_log_destination(std::string_view log_file, std::string_view output_file);
bool write_pass_reports(const pepp::tc::remarks::PassLog &log, const PassOptions &options,
                        const pepp::tc::tac::PrintIROptions &print_ir);

} // namespace term
