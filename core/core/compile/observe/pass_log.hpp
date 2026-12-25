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

#include <chrono>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/pass.hpp"
#include "core/integers.h"

namespace pepp::tc::observe {

enum class RemarkType { Applied, Missed, Analysis };

// For an unknown type, returns a marker rejected by readers of the log.
std::string_view remark_type_name(RemarkType type) noexcept;

struct RemarkLocation {
  std::string file;
  // One-based source line.
  u32 line;
};

struct Remark {
  RemarkType type;
  std::string name;
  std::string message;
  std::optional<RemarkLocation> location;
};

// Returns the remark on one line (e.g., "applied Inlined at main.c:3: ...").
std::string to_string(const Remark &remark);

// A function present after a pass run.
struct FunctionRecord {
  std::string name;
  std::vector<u64> counters;
  std::optional<std::string> text;
  bool changed = false;
  std::vector<Remark> remarks;
};

// A module snapshot at pipeline entry or after a pass.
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

std::string print_pass_log(const PassLog &log, CounterName counter_name);
nlohmann::json pass_log_json(const PassLog &log, CounterName counter_name);

} // namespace pepp::tc::observe
