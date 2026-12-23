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
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/ins.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/pass.hpp"
#include "core/integers.h"

namespace pepp::tc::support {
class SourceFileTable;
}

namespace pepp::tc::ssa {

struct Function;
struct Module;

struct MissedRemark {
  std::string_view name;
  // Completes a message ending in "because".
  std::string_view reason;
};

// The counters and remarks of the running pass. finish_pass() moves them into the log.
class PassContext {
public:
  // The source table must hold every file cited by IL locations. The log keeps remarks only from the given passes, so
  // by default it keeps none.
  explicit PassContext(const support::SourceFileTable &sources, std::vector<Pass> remark_passes = {});

  const support::SourceFileTable &sources() const noexcept { return _sources; }

  // Call before each pass, and finish_pass() after it.
  void start_pass(Pass pass);
  // Adds an amount to a function's counter. The counter must be one of the pass's own, numbered from
  // first_pass_counter.
  template <typename Counter>
    requires std::is_enum_v<Counter>
  void count(const Function &fn, Counter counter, u64 amount = 1) {
    count(fn, std::to_underlying(counter), amount);
  }
  // Returns true if the log keeps the running pass's remarks. If false, remark() throws, so check before formatting a
  // message.
  bool keeps_remarks() const noexcept { return _keeps_remarks; }
  void remark(const Function &fn, observe::RemarkType type, std::string name, std::string message,
              SourceLocationID location);
  // Moves the pass's counters and remarks into the run, summing counters over the module. Call after record_run(),
  // since the run must list functions in module order.
  void finish_pass(observe::PassRun &run, const Module &module);

private:
  void count(const Function &fn, u32 counter, u64 amount);

  struct FunctionEntry {
    // Index 0 holds counter first_pass_counter.
    std::vector<u64> counters;
    std::vector<observe::Remark> remarks;
  };

  const support::SourceFileTable &_sources;
  std::vector<Pass> _remark_passes;
  bool _keeps_remarks = false;
  std::unordered_map<const Function *, FunctionEntry> _entries;
};

} // namespace pepp::tc::ssa
