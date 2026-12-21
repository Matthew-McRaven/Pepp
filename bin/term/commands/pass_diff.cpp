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
#include "pass_diff.hpp"
#include <algorithm>
#include <cstddef>
#include <fmt/format.h>
#include <iostream>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include "core/ds/line_diff.hpp"
#include "frontend.hpp"

namespace {

using nlohmann::json;
using pepp::bts::LineDiff;

struct Snapshot {
  std::string label;
  std::string text;
};

std::string_view captured_text(const json &record, std::string_view label) {
  const auto text = record.find("text");
  if (text == record.end()) throw std::runtime_error(fmt::format("{} has no captured IL", label));
  return text->get_ref<const std::string &>();
}

std::string_view function_name(const json &function) { return function.at("name").get_ref<const std::string &>(); }

std::string module_text(const json &run, std::string_view label) {
  std::string text(captured_text(run, fmt::format("{} module preamble", label)));
  for (const auto &function : run.at("functions").get_ref<const json::array_t &>()) {
    if (!text.empty()) text += '\n';
    text += captured_text(function, fmt::format("{} @{}", label, function_name(function)));
  }
  return text;
}

Snapshot read_snapshot(const json::array_t &runs, std::size_t index, std::string_view selected_name) {
  if (index >= runs.size())
    throw std::runtime_error(fmt::format("run {} is out of range for {} runs", index, runs.size()));
  const auto &run = runs[index];
  auto label = fmt::format("run {} ({})", index, run.at("pass").get_ref<const std::string &>());
  if (selected_name.empty()) return {label, module_text(run, label)};

  const auto &functions = run.at("functions").get_ref<const json::array_t &>();
  const auto found = std::ranges::find(functions, selected_name, function_name);
  if (found == functions.end()) throw std::runtime_error(fmt::format("{} has no function @{}", label, selected_name));
  label += fmt::format(" @{}", selected_name);
  return {label, std::string(captured_text(*found, label))};
}

class PassDiffTask : public Task {
public:
  struct Options {
    std::string log_file;
    std::size_t from_index = 0;
    std::size_t to_index = 0;
    std::string function_name;
    bool side_by_side = false;
    int column_width = LineDiff::default_column_width;
  };

  explicit PassDiffTask(Options options) : _options(std::move(options)) {}
  int run() override;

private:
  Options _options;
};

int PassDiffTask::run() {
  const auto input = term::read_text(_options.log_file);
  if (!input) {
    std::cerr << fmt::format("error: cannot read pass log '{}'\n", _options.log_file);
    return 1;
  }

  try {
    const auto log = json::parse(*input);
    const auto &runs = log.at("runs").get_ref<const json::array_t &>();
    const auto from = read_snapshot(runs, _options.from_index, _options.function_name);
    const auto to = read_snapshot(runs, _options.to_index, _options.function_name);
    const LineDiff lines(from.text, to.text);
    const auto diff = _options.side_by_side ? lines.side_by_side(_options.column_width) : lines.unified();
    if (!diff.empty()) std::cout << fmt::format("--- {}\n+++ {}\n{}", from.label, to.label, diff);
  } catch (const json::exception &error) {
    std::cerr << fmt::format("error: invalid pass log '{}': {}\n", _options.log_file, error.what());
    return 1;
  } catch (const std::runtime_error &error) {
    std::cerr << fmt::format("error: {}\n", error.what());
    return 1;
  }
  return 0;
}

} // namespace

void registerPassDiff(CLI::App &app, task_factory_t &task, detail::SharedFlags &flags) {
  static PassDiffTask::Options opts;
  auto *cmd = app.add_subcommand("pass-diff", "Compare IL from two runs in a saved pass log");
  cmd->add_option("log", opts.log_file, "Pass log JSON file")->required();
  cmd->add_option("--from", opts.from_index, "Zero-based run index for the old IL")->required();
  cmd->add_option("--to", opts.to_index, "Zero-based run index for the new IL")->required();
  cmd->add_option("--function", opts.function_name, "Compare only this function by name");
  auto *side_by_side = cmd->add_flag("--side-by-side", opts.side_by_side, "Show old and new IL in adjacent columns");
  cmd->add_option("--truncate-at", opts.column_width, "Maximum width of each side-by-side column")
      ->capture_default_str()
      ->check(CLI::Range(LineDiff::min_column_width, 1024))
      ->needs(side_by_side);
  cmd->callback([&]() {
    flags.kind = detail::SharedFlags::Kind::TERM;
    task = [&]() { return std::make_unique<PassDiffTask>(opts); };
  });
}
