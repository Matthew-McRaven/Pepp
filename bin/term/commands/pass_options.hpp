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
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/ds/line_diff.hpp"

namespace CLI {
class App;
class Option;
} // namespace CLI

namespace term {

// The output format of a diff of two IL texts, named as in GNU diff.
struct DiffFormat {
  bool side_by_side = false;
  int column_width = pepp::bts::LineDiff::default_column_width;
  // Unchanged lines shown before and after each change.
  u32 context = pepp::bts::LineDiff::default_context;

  // Returns an empty string if the texts have the same lines.
  std::string render(const pepp::bts::LineDiff &lines) const;
};

// The options shared by cc and il.
struct PipelineOptions {
  std::optional<pepp::tc::ssa::OptimizationLevel> level;
  // How many passes run, counted from the start of the list. cc counts only the optimization passes.
  std::optional<u32> pass_limit;
  bool print_pipeline = false;
};

// Adds the options of il that inspect and verify passes.
struct PassOptions : PipelineOptions {
  std::vector<pepp::tc::Pass> passes;
  std::vector<pepp::tc::Pass> after;
  std::vector<pepp::tc::Pass> remarks;
  std::vector<std::string> functions;
  std::string log_file;
  std::string reproducer_file;
  pepp::tc::ssa::PassCaptureMode capture = pepp::tc::ssa::PassCaptureMode::None;
  DiffFormat diff_format;
  bool stats = false;
  bool time_passes = false;
  bool pass_summary = false;
  bool verify_determinism = false;
  bool verify_round_trip = false;
  bool reproducer_log = false;

  pepp::tc::ssa::PassSnapshotOptions snapshots() const;
};

// Returns the -O option.
CLI::Option *add_pipeline_options(CLI::App &command, PipelineOptions &options);
void add_pass_options(CLI::App &command, PassOptions &options);
void add_verify_flags(CLI::App &command, PassOptions &options);
CLI::Option *add_passes_option(CLI::App &command, std::vector<pepp::tc::Pass> &passes);
// Registers --side-by-side, --truncate-at and --diff-context. If the command has an option that enables diffs, pass it,
// and all three require that option.
void add_diff_format_options(CLI::App &command, DiffFormat &format, CLI::Option *diff_option = nullptr);
// If --pass-limit is set, prints each pass to stderr with its 1-based index and whether it runs.
void print_pass_messages(std::span<const pepp::tc::Pass> passes, const PipelineOptions &options);
// Calls print_pass_messages(), then returns the first --pass-limit passes, or all passes without the flag.
std::vector<pepp::tc::Pass> limit_passes(std::span<const pepp::tc::Pass> passes, const PipelineOptions &options);
// Prints the passes to stdout in the form accepted by --passes.
void print_pass_list(std::span<const pepp::tc::Pass> passes);
void run_pass_pipeline(pepp::tc::ssa::Module &module, std::span<const pepp::tc::Pass> passes,
                       pepp::tc::observe::PassLog &log, pepp::tc::ssa::PassContext &context,
                       const PassOptions &options, const pepp::tc::ssa::PassSnapshotOptions &snapshots);
bool check_log_destination(std::string_view log_file, std::string_view output_file);
bool check_reproducer_destination(std::string_view reproducer_file, std::string_view input_file);
bool write_pass_reports(const pepp::tc::observe::PassLog &log, const PassOptions &options,
                        const pepp::tc::ssa::PassSnapshotOptions &snapshots);

} // namespace term
