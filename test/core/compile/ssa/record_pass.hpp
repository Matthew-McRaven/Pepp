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

#include <catch/catch.hpp>
#include <utility>
#include "core/integers.h"
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/observe/pass_log.hpp"

// Returns the log record of the module's only function, including the counters and remarks in the context. Call after
// running the pass.
inline pepp::tc::observe::FunctionRecord record_pass(pepp::tc::ssa::PassContext &context, pepp::tc::Pass pass,
                                                     const pepp::tc::ssa::Module &module) {
  pepp::tc::observe::PassLog log;
  pepp::tc::ssa::record_run(log, pass, module);
  context.finish_pass(log.runs.back(), module);
  REQUIRE(log.runs.back().functions.size() == 1);
  return std::move(log.runs.back().functions[0]);
}

// Returns one of the record's counters, failing the test if no pass set it.
template <typename Counter> u64 counter_value(const pepp::tc::observe::FunctionRecord &record, Counter counter) {
  const auto index = std::to_underlying(counter);
  REQUIRE(index < record.counters.size());
  return record.counters[index];
}
