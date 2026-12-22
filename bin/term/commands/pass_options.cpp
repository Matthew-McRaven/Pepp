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
#include "pass_options.hpp"
#include <CLI11.hpp>
#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <iostream>
#include <nlohmann/json.hpp>
#include <ranges>
#include <system_error>
#include <unordered_map>
#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/ds/line_diff.hpp"
#include "core/langs/ssa/printer.hpp"
#include "frontend.hpp"
#include "repro_archive.hpp"

namespace term {
using namespace pepp::tc;
namespace {

std::vector<Pass> parse_passes(std::string_view option, const std::vector<std::string> &names) {
  std::vector<Pass> passes;
  passes.reserve(names.size());
  for (const auto &name : names) {
    const auto pass = find_pass(name);
    if (!pass || *pass == Pass::Input)
      throw CLI::ValidationError(std::string(option), fmt::format("unknown pass '{}'", name));
    passes.push_back(*pass);
  }
  return passes;
}

bool same_path(std::string_view left, std::string_view right) {
  if (left.empty() || right.empty()) return false;
  else if (left == right) return true;
  namespace fs = std::filesystem;
  std::error_code error;
  if (fs::equivalent(left, right, error)) return true;
  const auto base = fs::current_path(error);
  if (error) return false;
  const auto left_path = fs::weakly_canonical(base / left, error);
  if (error) return false;
  const auto right_path = fs::weakly_canonical(base / right, error);
  return !error && left_path == right_path;
}

void print_snapshot(const observe::PassRun &run) {
  const bool has_functions = std::ranges::any_of(run.functions, [](const auto &fn) { return fn.text.has_value(); });
  if (!run.text && !has_functions) return;
  std::cerr << fmt::format("; *** IL Dump After {} ***\n", pass_name(run.pass));
  if (run.text && !run.text->empty()) std::cerr << *run.text << '\n';
  for (const auto &fn : run.functions)
    if (fn.text) std::cerr << *fn.text << '\n';
}

void print_diff(Pass pass, const observe::FunctionRecord &fn, std::string_view before) {
  const auto diff = pepp::bts::LineDiff(before, *fn.text).unified();
  if (diff.empty()) return;
  std::cerr << fmt::format("; *** IL Diff After {} on @{} ***\n--- @{} (before)\n+++ @{} (after)\n{}",
                           pass_name(pass), fn.name, fn.name, fn.name, diff);
}

void print_stats(Pass pass, const observe::FunctionRecord &fn, std::span<const u64> before) {
  for (u32 i = 0; i < fn.counters.size(); ++i) {
    const u64 previous_count = i < before.size() ? before[i] : 0;
    const u64 current_count = fn.counters[i];
    if (previous_count == current_count) continue;
    const auto name = ssa::il_counter_name(i);
    const bool increased = current_count > previous_count;
    const u64 delta = increased ? current_count - previous_count : previous_count - current_count;
    std::cerr << fmt::format("{} @{}: {} {} -> {} ({}{})\n", pass_name(pass), fn.name, name, previous_count,
                             current_count, increased ? '+' : '-', delta);
  }
}

struct FunctionSnapshot {
  std::span<const u64> counters;
  std::string_view text;
};

void print_pass_reports(const observe::PassLog &log, const PassOptions &options,
                        const ssa::PassSnapshotOptions &snapshots) {
  const bool show_diffs = snapshots.capture == ssa::PassCaptureMode::ChangedFunctions;
  std::unordered_map<std::string_view, FunctionSnapshot> previous;
  for (const auto &run : log.runs) {
    if (snapshots.captures_pass_snapshot(run.pass)) print_snapshot(run);
    if (!show_diffs && !options.stats) continue;
    std::unordered_map<std::string_view, FunctionSnapshot> current;
    for (const auto &fn : run.functions) {
      if (!snapshots.selects(fn.name)) continue;
      const auto found = previous.find(fn.name);
      const auto before = found != previous.end() ? found->second : FunctionSnapshot{};
      if (run.pass != Pass::Input) {
        if (show_diffs && fn.changed && fn.text) print_diff(run.pass, fn, before.text);
        if (options.stats) print_stats(run.pass, fn, before.counters);
      }
      current.emplace(fn.name, FunctionSnapshot{fn.counters, fn.text ? std::string_view(*fn.text) : before.text});
    }
    previous = std::move(current);
  }
}

void print_timings(const observe::PassLog &log) {
  for (std::size_t i = 0; i < log.runs.size(); ++i) {
    const auto &run = log.runs[i];
    if (run.duration) std::cerr << fmt::format("run {} ({}): {} ns\n", i, pass_name(run.pass), run.duration->count());
  }
}

// Returns the passes in the form accepted by --passes.
std::string pass_list_text(std::span<const Pass> passes) {
  return fmt::format("{}", fmt::join(passes | std::views::transform(pass_name), ","));
}

std::string pass_log_json_text(const observe::PassLog &log) {
  const auto counter_name = [](Pass, u32 index) { return ssa::il_counter_name(index); };
  return observe::pass_log_json(log, counter_name).dump(2) + '\n';
}

} // namespace

ssa::PassSnapshotOptions PassOptions::snapshots(const support::SourceFileTable &sources) const {
  return {sources, after, functions, capture};
}

CLI::Option *add_pass_list_option(CLI::App &command, std::vector<Pass> &passes) {
  return command
      .add_option_function<std::vector<std::string>>(
          "--passes", [&passes](const auto &names) { passes = parse_passes("--passes", names); },
          "Run the listed IL passes in order")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<names>");
}

void add_pass_options(CLI::App &command, PassOptions &options) {
  using ssa::PassCaptureMode;
  auto *passes = add_pass_list_option(command, options.passes);
  command
      .add_option_function<int>(
          "-O", [&options](int level) { options.level = static_cast<ssa::OptimizationLevel>(level); },
          "Run the passes of an optimization level (0, 1 or 2)")
      ->check(CLI::Range(int{std::to_underlying(ssa::OptimizationLevel::O0)},
                         int{std::to_underlying(ssa::OptimizationLevel::O2)}))
      ->option_text("<level>")
      ->excludes(passes);
  command.add_flag("--print-pipeline-passes", options.print_pipeline, "Print the pass list and exit");
  auto *print_after = command
      .add_option_function<std::vector<std::string>>(
          "--print-after", [&options](const auto &names) {
            options.after = parse_passes("--print-after", names);
            options.capture = PassCaptureMode::SelectedPasses;
          },
          "Print IL after the selected passes")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<names>");
  auto *print_after_all = command
      .add_flag_callback("--print-after-all", [&options] { options.capture = PassCaptureMode::EveryPass; },
                         "Print IL after each pass")
      ->excludes(print_after);
  command.add_option("--filter-functions", options.functions, "Select functions for IL dumps, diffs and statistics")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<names>");
  command
      .add_flag_callback("--print-changed", [&options] { options.capture = PassCaptureMode::ChangedFunctions; },
                         "Print a unified diff for each function changed by a pass")
      ->excludes(print_after)
      ->excludes(print_after_all);
  command.add_flag("--stats", options.stats, "Print changes to per-function pass counters");
  command.add_flag("--time-passes", options.time_passes, "Print elapsed time for each pass run");
  command.add_flag("--verify-analyses", options.verify_analyses,
                   "Recompute the analyses preserved by each pass, and fail on a difference");
  command.add_option("--save-log", options.log_file, "Write the pass log as JSON ('-' for stdout)")
      ->option_text("<file>");
  auto *reproducer = command.add_option("--reproducer", options.reproducer_file,
                                        "Write a tar.zst archive if a pass fails")->option_text("<file>");
  command.add_flag("--reproducer-log", options.reproducer_log, "Include the completed pass runs in the reproducer")
      ->needs(reproducer);
}

void print_pass_list(std::span<const Pass> passes) {
  std::cout << pass_list_text(passes) << '\n';
}

void run_pass_pipeline(ssa::Module &module, std::span<const Pass> passes, observe::PassLog &log,
                       const PassOptions &options, const ssa::PassSnapshotOptions &snapshots) {
  ssa::PassRunOptions run_options{.snapshots = &snapshots, .verify_analyses = options.verify_analyses};
  if (options.reproducer_file.empty() || passes.empty()) {
    ssa::run_passes(module, passes, log, run_options);
    return;
  }

  auto input = ssa::to_string(module, snapshots.sources);
  const auto write_reproducer = [&](std::span<const Pass> attempted) {
    try {
      ReproArchive archive;
      archive.argv = {"pepp-term", "il", "input.ssa", "--passes=" + pass_list_text(attempted)};
      if (options.verify_analyses) archive.argv.emplace_back("--verify-analyses");
      archive.files.emplace("input.ssa", std::move(input));
      if (options.reproducer_log) archive.files.emplace("pass-log.json", pass_log_json_text(log));
      write_repro_archive(options.reproducer_file, archive);
      std::cerr << fmt::format("wrote reproducer '{}'\n", options.reproducer_file);
    } catch (const std::exception &error) {
      std::cerr << fmt::format("error: could not write reproducer '{}': {}\n", options.reproducer_file, error.what());
    }
  };
  run_options.on_failure = write_reproducer;
  ssa::run_passes(module, passes, log, run_options);
}

bool check_log_destination(std::string_view log_file, std::string_view output_file) {
  if (log_file != output_file && (log_file == "-" || output_file == "-")) return true;
  else if (!same_path(log_file, output_file)) return true;
  std::cerr << fmt::format("error: the pass log and compiler output both use '{}'\n", log_file);
  return false;
}

bool check_reproducer_destination(std::string_view reproducer_file, std::string_view input_file) {
  if (!same_path(reproducer_file, input_file)) return true;
  std::cerr << fmt::format("error: the reproducer and compiler input both use '{}'\n", reproducer_file);
  return false;
}

bool write_pass_reports(const observe::PassLog &log, const PassOptions &options,
                        const ssa::PassSnapshotOptions &snapshots) {
  print_pass_reports(log, options, snapshots);
  if (options.time_passes) print_timings(log);
  if (options.log_file.empty()) return true;
  return write_output(options.log_file, pass_log_json_text(log));
}

} // namespace term
