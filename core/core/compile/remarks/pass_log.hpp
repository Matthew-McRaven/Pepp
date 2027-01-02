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

#include <array>
#include <chrono>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/pass.hpp"
#include "core/integers.h"

namespace pepp::tc::remarks {

enum class RemarkType { Passed, Missed, Analysis };

// For an unknown type, returns a marker rejected by readers of the log.
std::string_view to_string(RemarkType type) noexcept;

struct RemarkLocation {
  std::string file;
  // One-based source line.
  u32 line;
};

// A name or number in a remark's message. Owns a name, since the log outlives the module.
using Argument = std::variant<u32, std::string>;

struct Remark {
  // An enumerator of the pass's own remarks (e.g., PromoteRemark).
  u32 name;
  // A message may use only the leading arguments.
  std::array<Argument, 3> arguments;
  std::optional<RemarkLocation> location;
};

struct RemarkInfo {
  RemarkType type;
  std::string_view name;
  // Replacement fields receive the remark's arguments in order.
  std::string_view message;
};

std::string format_message(const Remark &remark, const RemarkInfo &info);
// Returns the remark on one line (e.g., "passed Inlined at main.c:3: ...").
std::string to_string(const Remark &remark, const RemarkInfo &info);

// A function present after a pass run.
struct FunctionRecord {
  std::string name;
  std::vector<u64> counters;
  std::optional<std::string> text;
  bool changed = false;
  std::vector<Remark> remarks;
};

// The log's entry for one pass, or for the pipeline's input.
struct PassRun {
  Pass pass = Pass::Input;
  std::vector<FunctionRecord> functions;
  std::vector<u64> counters;
  std::optional<std::string> text;
  // Elapsed transform time, measured before verification. Run 0 has no duration.
  std::optional<std::chrono::nanoseconds> duration;
};

struct PassLog {
  // Run 0 describes the input to the pass pipeline.
  std::vector<PassRun> runs;
};

// Returns a unique name within the run, or an empty view for an unknown counter index.
using CounterName = std::string_view (*)(Pass pass, u32 index);

nlohmann::json pass_log_json(const PassLog &log, CounterName counter_name,
                             const RemarkInfo &(*remark_info)(Pass pass, u32 name));

} // namespace pepp::tc::remarks
