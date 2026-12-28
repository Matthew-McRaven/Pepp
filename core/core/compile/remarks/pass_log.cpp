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
#include "core/compile/remarks/pass_log.hpp"
#include <fmt/args.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <utility>

namespace pepp::tc::remarks {

std::string_view to_string(RemarkType type) noexcept {
  switch (type) {
  case RemarkType::Passed: return "passed";
  case RemarkType::Missed: return "missed";
  case RemarkType::Analysis: return "analysis";
  }
  return "<<UNKNOWN REMARK TYPE>>";
}

std::string format_message(const Remark &remark, const RemarkInfo &info) {
  fmt::dynamic_format_arg_store<fmt::format_context> arguments;
  for (const auto &argument : remark.arguments)
    std::visit([&](const auto &value) { arguments.push_back(value); }, argument);
  return fmt::vformat(info.message, arguments);
}

std::string to_string(const Remark &remark, const RemarkInfo &info) {
  const auto where = remark.location ? fmt::format(" at {}:{}", remark.location->file, remark.location->line) : "";
  return fmt::format("{} {}{}: {}", to_string(info.type), info.name, where, format_message(remark, info));
}

namespace {

std::string counter_label(CounterName counter_name, Pass pass, u32 index) {
  const auto name = counter_name(pass, index);
  return name.empty() ? fmt::format("counter[{}]", index) : std::string(name);
}

nlohmann::json counters_json(const std::vector<u64> &counters, Pass pass, CounterName counter_name) {
  auto json = nlohmann::json::object();
  for (u32 i = 0; i < counters.size(); ++i) json[counter_label(counter_name, pass, i)] = counters[i];
  return json;
}

nlohmann::json remark_json(const Remark &remark, const RemarkInfo &info) {
  nlohmann::json json = {
      {"type", to_string(info.type)}, {"name", info.name}, {"message", format_message(remark, info)}};
  if (remark.location) json["location"] = {{"file", remark.location->file}, {"line", remark.location->line}};
  return json;
}

nlohmann::json function_json(const FunctionRecord &function, Pass pass, CounterName counter_name,
                             const RemarkInfo &(*remark_info)(Pass, u32)) {
  auto remarks = nlohmann::json::array();
  for (const auto &remark : function.remarks) remarks.push_back(remark_json(remark, remark_info(pass, remark.name)));
  nlohmann::json json = {{"name", function.name},
                        {"counters", counters_json(function.counters, pass, counter_name)},
                        {"changed", function.changed},
                        {"remarks", std::move(remarks)}};
  if (function.text) json["text"] = *function.text;
  return json;
}

} // namespace

nlohmann::json pass_log_json(const PassLog &log, CounterName counter_name,
                             const RemarkInfo &(*remark_info)(Pass, u32)) {
  auto runs = nlohmann::json::array();
  for (const auto &run : log.runs) {
    auto functions = nlohmann::json::array();
    for (const auto &function : run.functions)
      functions.push_back(function_json(function, run.pass, counter_name, remark_info));
    nlohmann::json json = {{"index", runs.size()},
                           {"pass", to_string(run.pass)},
                           {"counters", counters_json(run.counters, run.pass, counter_name)},
                           {"functions", std::move(functions)}};
    if (run.text) json["text"] = *run.text;
    if (run.duration) json["duration_ns"] = run.duration->count();
    runs.push_back(std::move(json));
  }
  return {{"runs", std::move(runs)}};
}

} // namespace pepp::tc::remarks
