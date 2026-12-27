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
#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <iostream>
#include <nlohmann/json.hpp>
#include <ranges>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/ds/line_diff.hpp"
#include "core/langs/ssa/parser.hpp"
#include "core/langs/ssa/printer.hpp"
#include "core/math/bitmanip/strings.hpp"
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

// Returns the level closest to GCC's -O<text>, or nullopt if GCC rejects the text.
std::optional<ssa::OptimizationLevel> parse_level(std::string_view text) {
  using enum ssa::OptimizationLevel;
  if (text == "0") return O0;
  else if (text == "1" || text == "g") return O1;
  else if (text == "s" || text == "z" || text == "fast") return O2;
  else if (!text.empty() && std::ranges::all_of(text, bits::is_ascii_digit)) return O2;
  return std::nullopt;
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

void print_diff(Pass pass, const observe::FunctionRecord &fn, std::string_view before, const PassOptions &options) {
  const auto diff = options.diff_format.render(pepp::bts::LineDiff(before, *fn.text));
  if (diff.empty()) return;
  std::cerr << fmt::format("; *** IL Diff After {} on @{} ***\n--- @{} (before)\n+++ @{} (after)\n{}",
                           pass_name(pass), fn.name, fn.name, fn.name, diff);
}

// A shared counter measures the IL, so print its change since the previous run. A pass's own counter starts at zero
// in each run, so print only its value.
void print_stats(Pass pass, const observe::FunctionRecord &fn, std::span<const u64> before) {
  for (u32 i = 0; i < fn.counters.size(); ++i) {
    const u64 previous_count = i < ssa::first_pass_counter && i < before.size() ? before[i] : 0;
    const u64 current_count = fn.counters[i];
    if (previous_count == current_count) continue;
    const auto name = ssa::counter_name(pass, i);
    if (i >= ssa::first_pass_counter) {
      std::cerr << fmt::format("{} @{}: {} {}\n", pass_name(pass), fn.name, name, current_count);
    } else {
      const bool increased = current_count > previous_count;
      const u64 delta = increased ? current_count - previous_count : previous_count - current_count;
      std::cerr << fmt::format("{} @{}: {} {} -> {} ({}{})\n", pass_name(pass), fn.name, name, previous_count,
                               current_count, increased ? '+' : '-', delta);
    }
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
        if (show_diffs && fn.changed && fn.text) print_diff(run.pass, fn, before.text, options);
        if (options.stats) print_stats(run.pass, fn, before.counters);
      }
      current.emplace(fn.name, FunctionSnapshot{fn.counters, fn.text ? std::string_view(*fn.text) : before.text});
    }
    previous = std::move(current);
  }
}

void print_remarks(const observe::PassLog &log, const ssa::PassSnapshotOptions &snapshots) {
  for (const auto &run : log.runs)
    for (const auto &fn : run.functions) {
      if (!snapshots.selects(fn.name)) continue;
      for (const auto &remark : fn.remarks) {
        if (remark.location) std::cerr << fmt::format("{}:{}: ", remark.location->file, remark.location->line);
        std::cerr << fmt::format("remark: @{}: {} [{} {} {}]\n", fn.name, remark.message, pass_name(run.pass),
                                 observe::remark_type_name(remark.type), remark.name);
      }
    }
}

void print_timings(const observe::PassLog &log) {
  for (std::size_t i = 0; i < log.runs.size(); ++i) {
    const auto &run = log.runs[i];
    if (run.duration) std::cerr << fmt::format("run {} ({}): {} ns\n", i, pass_name(run.pass), run.duration->count());
  }
}

// Returns the module's instruction count after a run.
i64 instruction_count(const observe::PassRun &run) {
  return static_cast<i64>(run.counters[std::to_underlying(ssa::IlCounter::Instructions)]);
}

void print_pass_summary(const observe::PassLog &log) {
  if (log.runs.empty()) return;
  const auto &input = log.runs.front();
  std::cerr << fmt::format("run 0 ({}): {} instructions\n", pass_name(input.pass), instruction_count(input));
  std::chrono::nanoseconds total{0};
  for (std::size_t i = 1; i < log.runs.size(); ++i) {
    const auto &previous = log.runs[i - 1];
    const auto &run = log.runs[i];
    const auto duration = run.duration.value_or(std::chrono::nanoseconds{0});
    total += duration;
    const auto instructions = instruction_count(run);
    const auto changed = std::ranges::count_if(run.functions, &observe::FunctionRecord::changed);
    std::cerr << fmt::format("run {} ({}): {} ns, {} instructions ({:+}), {}/{} functions changed\n", i,
                             pass_name(run.pass), duration.count(), instructions,
                             instructions - instruction_count(previous), changed, run.functions.size());
  }
  const auto instructions = instruction_count(log.runs.back());
  std::cerr << fmt::format("total: {} ns, {} instructions ({:+})\n", total.count(), instructions,
                           instructions - instruction_count(input));
}

// Returns the passes in the form accepted by --passes.
std::string pass_list_text(std::span<const Pass> passes) {
  return fmt::format("{}", fmt::join(passes | std::views::transform(pass_name), ","));
}

// Parses IL written by the printer into an empty module. Throws std::logic_error if the parser rejects the text.
void parse_printed(std::string_view text, ssa::Module &module, support::SourceFileTable &sources,
                   std::string_view origin) {
  DiagnosticTable diagnostics;
  ssa::parse(diagnostics, module, sources, text, sources.find_or_add("printed.ssa"));
  if (diagnostics.count(Severity::Error) == 0) return;
  print_diagnostics(diagnostics, sources);
  throw std::logic_error(fmt::format("the IL printed {} does not parse", origin));
}

// Throws std::logic_error with a unified diff if the two texts differ.
void require_same_text(std::string_view expected, std::string_view actual, std::string_view mismatch) {
  if (expected == actual) return;
  throw std::logic_error(fmt::format("{}\n{}", mismatch, pepp::bts::LineDiff(expected, actual).unified()));
}

// Throws std::logic_error if the printed module does not parse, or if the parsed copy prints differently.
void verify_round_trip(const ssa::Module &module, const support::SourceFileTable &sources, Pass pass) {
  const auto text = ssa::to_string(module, sources);
  const auto origin = fmt::format("after {}", pass_name(pass));
  support::SourceFileTable parsed_sources;
  ssa::Module parsed;
  parse_printed(text, parsed, parsed_sources, origin);
  const auto mismatch = fmt::format("the IL printed {} changes when reparsed:", origin);
  require_same_text(text, ssa::to_string(parsed, parsed_sources), mismatch);
}

// Parses the text twice, runs the passes on each module, and throws std::logic_error if the two print differently.
void verify_determinism(std::string_view input, std::span<const Pass> passes) {
  std::array<std::string, 2> results;
  for (auto &result : results) {
    support::SourceFileTable sources;
    ssa::Module module;
    observe::PassLog log;
    parse_printed(input, module, sources, "before the first pass");
    ssa::PassContext context(sources);
    ssa::run_passes(module, passes, log, context, {.records_il = false});
    result = ssa::to_string(module, sources);
  }
  require_same_text(results[0], results[1], "the passes gave different IL for two parses of the same input:");
}

std::string pass_log_json_text(const observe::PassLog &log) {
  const auto counter_name = [](Pass pass, u32 index) { return ssa::counter_name(pass, index); };
  return observe::pass_log_json(log, counter_name).dump(2) + '\n';
}

// A flag that enables one verification after the passes.
struct VerifyFlag {
  const char *name;
  bool PassOptions::*enabled;
  const char *help;
};

const std::array verify_flags{
    VerifyFlag{"--verify-determinism", &PassOptions::verify_determinism,
               "Run the passes on two parses of the input, and fail if the results differ"},
    VerifyFlag{"--verify-round-trip", &PassOptions::verify_round_trip,
               "Reparse the IL after each pass, and fail if it prints differently"},
};

} // namespace

ssa::PassSnapshotOptions PassOptions::snapshots() const {
  return {after, functions, capture};
}

namespace {
CLI::Option *add_pass_list_option(CLI::App &command, const std::string &flag, std::vector<Pass> &passes,
                                  const std::string &help) {
  return command
      .add_option_function<std::vector<std::string>>(
          flag, [&passes, flag](const auto &names) { passes = parse_passes(flag, names); }, help)
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<names>");
}

// Returns the union of the numbers and ranges (e.g., 1-4,7).
pepp::core::IntervalSet<u32> parse_intervals(const std::vector<std::string> &intervals) {
  pepp::core::IntervalSet<u32> ret;
  for (const std::string_view interval : intervals) {
    const auto dash = interval.find('-');
    const auto lower = bits::from_chars_exact<u32>(interval.substr(0, dash));
    const auto upper = dash == std::string_view::npos ? lower : bits::from_chars_exact<u32>(interval.substr(dash + 1));
    if (!lower || !upper || *upper < *lower)
      throw CLI::ValidationError("--opt-bisect", fmt::format("invalid interval '{}'", interval));
    ret.insert(*lower, *upper);
  }
  return ret;
}
} // namespace

void print_pass_messages(std::span<const Pass> passes, const PipelineOptions &options) {
  const auto &opt_bisect = options.opt_bisect;
  if (!opt_bisect.intervals && opt_bisect.disabled.empty()) return;
  for (u32 i = 0; i < passes.size(); ++i)
    std::cerr << fmt::format("BISECT: {} pass ({}) {}\n",
                             opt_bisect.should_run_pass(passes[i], i + 1) ? "running" : "NOT running", i + 1,
                             pass_name(passes[i]));
}

std::vector<Pass> limit_passes(std::span<const Pass> passes, const PipelineOptions &options) {
  print_pass_messages(passes, options);
  return options.opt_bisect.limit_passes(passes);
}

CLI::Option *add_passes_option(CLI::App &command, std::vector<Pass> &passes) {
  return add_pass_list_option(command, "--passes", passes, "Run the listed IL passes in order");
}

std::string DiffFormat::render(const pepp::bts::LineDiff &lines) const {
  return side_by_side ? lines.side_by_side(column_width, context) : lines.unified(context);
}

void add_diff_format_options(CLI::App &command, DiffFormat &format, CLI::Option *diff_option) {
  auto *side_by_side =
      command.add_flag("--side-by-side", format.side_by_side, "Show old and new IL in adjacent columns");
  auto *width = command.add_option("--truncate-at", format.column_width, "Maximum width of each side-by-side column")
                    ->capture_default_str()
                    ->check(CLI::Range(pepp::bts::LineDiff::min_column_width, 1024))
                    ->needs(side_by_side);
  auto *context =
      command.add_option("--diff-context", format.context, "Unchanged lines shown before and after each change")
          ->capture_default_str()
          ->type_name("<lines>");
  if (diff_option)
    for (auto *option : {side_by_side, width, context}) option->needs(diff_option);
}

CLI::Option *add_pipeline_options(CLI::App &command, PipelineOptions &options) {
  command.add_flag("--print-pipeline-passes", options.print_pipeline, "Print the pass list and exit");
  auto *pass_limit =
      command
          .add_option_function<u32>(
              "--pass-limit",
              [&options](u32 count) {
                auto &intervals = options.opt_bisect.intervals.emplace();
                if (count) intervals.insert(1, count);
              },
              "Run only the first <count> passes, and print which run or are skipped. cc counts only optimization "
              "passes, and restores SSA form after those it runs, so a limit ending after gvn tests gvn and gcm "
              "together")
          ->option_text("<count>");
  command
      .add_option_function<std::vector<std::string>>(
          "--opt-bisect",
          [&options](const auto &intervals) { options.opt_bisect.intervals = parse_intervals(intervals); },
          "Run only the passes numbered in the list (e.g., 1-4,7), and print which run or are skipped")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<intervals>")
      ->excludes(pass_limit);
  add_pass_list_option(command, "--opt-disable", options.opt_bisect.disabled,
                       "Do not run the listed passes, except to restore SSA form");
  return command
      .add_option_function<std::string>(
          "-O",
          [&options](const std::string &text) {
            options.level = parse_level(text);
            if (!options.level)
              throw CLI::ValidationError("-O", "argument should be a non-negative integer, 'g', 's', 'z' or 'fast'");
          },
          "Run the passes of an optimization level. Levels above 2, 's', 'z' and 'fast' run 2, and 'g' runs 1")
      ->take_last()
      ->option_text("<level>");
}

void add_pass_options(CLI::App &command, PassOptions &options) {
  using ssa::PassCaptureMode;
  auto *passes = add_passes_option(command, options.passes);
  add_pipeline_options(command, options)->excludes(passes);
  add_pass_list_option(command, "--remarks", options.remarks, "Print remarks from the listed passes");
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
  command
      .add_option("--filter-functions", options.functions,
                  "Select functions for IL dumps, diffs, statistics and remarks")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->option_text("<names>");
  auto *print_changed =
      command
          .add_flag_callback("--print-changed", [&options] { options.capture = PassCaptureMode::ChangedFunctions; },
                             "Print a unified diff, or side-by-side columns with --side-by-side, for each function "
                             "changed by a pass")
          ->excludes(print_after)
          ->excludes(print_after_all);
  add_diff_format_options(command, options.diff_format, print_changed);
  command.add_flag("--stats", options.stats, "Print, for each function, the counters changed or set by each pass");
  command.add_flag("--time-passes", options.time_passes, "Print elapsed time for each pass run");
  command.add_flag("--pass-summary", options.pass_summary,
                   "Print each pass run's duration, instruction count and number of changed functions");
  add_verify_flags(command, options);
  command.add_option("--save-log", options.log_file, "Write the pass log as JSON ('-' for stdout)")
      ->option_text("<file>");
  auto *reproducer = command
                         .add_option("--reproducer", options.reproducer_file,
                                     "Write a tar.zst archive if a pass or a verification fails")
                         ->option_text("<file>");
  command.add_flag("--reproducer-log", options.reproducer_log, "Include the completed pass runs in the reproducer")
      ->needs(reproducer);
}

void add_verify_flags(CLI::App &command, PassOptions &options) {
  for (const auto &flag : verify_flags) command.add_flag(flag.name, options.*flag.enabled, flag.help);
}

void print_pass_list(std::span<const Pass> passes) {
  std::cout << pass_list_text(passes) << '\n';
}

void run_pass_pipeline(ssa::Module &module, std::span<const Pass> passes, observe::PassLog &log,
                       ssa::PassContext &context, const PassOptions &options,
                       const ssa::PassSnapshotOptions &snapshots) {
  const bool records_il = options.stats || options.pass_summary || !options.log_file.empty() || options.reproducer_log;
  ssa::PassRunOptions run_options{.snapshots = &snapshots, .records_il = records_il};
  const bool reproduce = !options.reproducer_file.empty() && !passes.empty();
  const bool stepped = options.verify_round_trip && !passes.empty();
  const bool keep_input = reproduce || options.verify_determinism;
  const auto input = keep_input ? ssa::to_string(module, context.sources()) : std::string{};
  // Writes a reproducer that runs a prefix of the pass list.
  const auto write_reproducer = [&](std::size_t count) {
    try {
      ReproArchive archive;
      archive.argv = {"pepp-term", "il", "input.ssa", "--passes=" + pass_list_text(passes.first(count))};
      for (const auto &flag : verify_flags)
        if (options.*flag.enabled) archive.argv.emplace_back(flag.name);
      archive.files.emplace("input.ssa", input);
      if (options.reproducer_log) archive.files.emplace("pass-log.json", pass_log_json_text(log));
      write_repro_archive(options.reproducer_file, archive);
      std::cerr << fmt::format("wrote reproducer '{}'\n", options.reproducer_file);
    } catch (const std::exception &error) {
      std::cerr << fmt::format("error: could not write reproducer '{}': {}\n", options.reproducer_file, error.what());
    }
  };
  // Count of passes run by earlier run_passes calls. on_failure receives only the current call's passes.
  std::size_t completed_passes = 0;
  if (reproduce) run_options.on_failure = [&](std::span<const Pass> attempted) {
    write_reproducer(completed_passes + attempted.size());
  };
  // If the verification throws, write a reproducer of the leading passes and rethrow.
  const auto check = [&](std::size_t count, const auto &verify) {
    try {
      verify();
    } catch (...) {
      if (reproduce) write_reproducer(count);
      throw;
    }
  };

  if (!stepped) {
    ssa::run_passes(module, passes, log, context, run_options);
  } else {
    // Reject an invalid pass list before any pass runs, since each run_passes call below sees one pass.
    ssa::check_pass_pipeline(passes, module.form);
    for (; completed_passes < passes.size(); ++completed_passes) {
      ssa::run_passes(module, passes.subspan(completed_passes, 1), log, context, run_options);
      const auto pass = passes[completed_passes];
      check(completed_passes + 1, [&] { verify_round_trip(module, context.sources(), pass); });
    }
  }
  if (options.verify_determinism) check(passes.size(), [&] { verify_determinism(input, passes); });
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
  print_remarks(log, snapshots);
  print_pass_reports(log, options, snapshots);
  if (options.time_passes) print_timings(log);
  if (options.pass_summary) print_pass_summary(log);
  if (options.log_file.empty()) return true;
  return write_output(options.log_file, pass_log_json_text(log));
}

} // namespace term
