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
#include "core/compile/observe/pass_log.hpp"
#include <fmt/format.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <ranges>
#include <utility>

namespace pepp::tc::observe {

std::string_view remark_type_name(RemarkType type) noexcept {
  switch (type) {
  case RemarkType::Applied: return "applied";
  case RemarkType::Missed: return "missed";
  case RemarkType::Analysis: return "analysis";
  }
  return "<<UNKNOWN REMARK TYPE>>";
}

namespace {

std::string counter_label(CounterName counter_name, Pass pass, u32 index) {
  const auto name = counter_name(pass, index);
  return name.empty() ? fmt::format("counter[{}]", index) : std::string(name);
}

void print_counters(std::string &out, std::string_view indent, const std::vector<u64> &counters, Pass pass,
                    CounterName counter_name) {
  out += indent;
  out += "counters:";
  for (u32 i = 0; i < counters.size(); ++i) {
    if (counters[i] != 0)
      fmt::format_to(std::back_inserter(out), " {}={}", counter_label(counter_name, pass, i), counters[i]);
  }
  out += '\n';
}

void print_il(std::string &out, std::string_view indent, std::string_view text) {
  fmt::format_to(std::back_inserter(out), "{}IL:\n", indent);
  if (text.ends_with('\n')) text.remove_suffix(1);
  for (const auto line : std::views::split(text, '\n'))
    fmt::format_to(std::back_inserter(out), "{}  {}\n", indent, std::string_view(line.begin(), line.end()));
}

void print_remark(std::string &out, const Remark &remark) {
  fmt::format_to(std::back_inserter(out), "    {} {}", remark_type_name(remark.type), remark.name);
  if (remark.location)
    fmt::format_to(std::back_inserter(out), " at {}:{}", remark.location->file, remark.location->line);
  fmt::format_to(std::back_inserter(out), ": {}\n", remark.message);
}

nlohmann::json counters_json(const std::vector<u64> &counters, Pass pass, CounterName counter_name) {
  auto json = nlohmann::json::object();
  for (u32 i = 0; i < counters.size(); ++i) json[counter_label(counter_name, pass, i)] = counters[i];
  return json;
}

nlohmann::json remark_json(const Remark &remark) {
  nlohmann::json json = {{"type", remark_type_name(remark.type)}, {"name", remark.name}, {"message", remark.message}};
  if (remark.location) json["location"] = {{"file", remark.location->file}, {"line", remark.location->line}};
  return json;
}

nlohmann::json function_json(const FunctionRecord &function, Pass pass, CounterName counter_name) {
  auto remarks = nlohmann::json::array();
  for (const auto &remark : function.remarks) remarks.push_back(remark_json(remark));
  nlohmann::json json = {{"name", function.name},
                        {"counters", counters_json(function.counters, pass, counter_name)},
                        {"changed", function.changed},
                        {"remarks", std::move(remarks)}};
  if (function.text) json["text"] = *function.text;
  return json;
}

} // namespace

std::string print_pass_log(const PassLog &log, CounterName counter_name) {
  std::string out;
  for (std::size_t i = 0; i < log.runs.size(); ++i) {
    const auto &run = log.runs[i];
    fmt::format_to(std::back_inserter(out), "{} {}", i, pass_name(run.pass));
    if (run.duration) fmt::format_to(std::back_inserter(out), " ({} ns)", run.duration->count());
    out += '\n';
    print_counters(out, "  ", run.counters, run.pass, counter_name);
    if (run.text) print_il(out, "  ", *run.text);
    for (const auto &function : run.functions) {
      fmt::format_to(std::back_inserter(out), "  @{}{}\n", function.name, function.changed ? " (changed)" : "");
      print_counters(out, "    ", function.counters, run.pass, counter_name);
      if (function.text) print_il(out, "    ", *function.text);
      for (const auto &remark : function.remarks) print_remark(out, remark);
    }
  }
  return out;
}

nlohmann::json pass_log_json(const PassLog &log, CounterName counter_name) {
  auto runs = nlohmann::json::array();
  for (const auto &run : log.runs) {
    auto functions = nlohmann::json::array();
    for (const auto &function : run.functions) functions.push_back(function_json(function, run.pass, counter_name));
    nlohmann::json json = {{"index", runs.size()},
                          {"pass", pass_name(run.pass)},
                          {"counters", counters_json(run.counters, run.pass, counter_name)},
                          {"functions", std::move(functions)}};
    if (run.text) json["text"] = *run.text;
    if (run.duration) json["duration_ns"] = run.duration->count();
    runs.push_back(std::move(json));
  }
  return {{"runs", std::move(runs)}};
}

} // namespace pepp::tc::observe
