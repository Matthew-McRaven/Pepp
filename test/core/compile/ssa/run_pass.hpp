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
#include <catch/catch.hpp>
#include <initializer_list>
#include <string_view>
#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/integers.h"
#include "parse_function.hpp"

// Runs one pass on the Module, and returns the log. Callers list the passes which produced the IL to set its form, and
// run_module_pass() only logs them. Throws if the pass reports an error or the result fails verification.
inline pepp::tc::observe::PassLog run_module_pass(pepp::tc::ssa::Module &module,
                                                  const pepp::tc::support::SourceFileTable &sources,
                                                  pepp::tc::Pass pass, std::initializer_list<pepp::tc::Pass> earlier) {
  pepp::tc::observe::PassLog log;
  pepp::tc::ssa::record_run(log, pepp::tc::Pass::Input, module);
  for (const pepp::tc::Pass previous : earlier) pepp::tc::ssa::record_run(log, previous, module);
  pepp::tc::ssa::PassContext context(sources, {pass});
  const pepp::tc::ssa::PassSnapshotOptions snapshots{.capture = pepp::tc::ssa::PassCaptureMode::EveryPass};
  pepp::tc::ssa::run_passes(module, std::array{pass}, log, context, {.snapshots = &snapshots, .verify_analyses = true});
  return log;
}

// Like run_module_pass(), but parses text holding one function and returns its log record with the printed result.
inline pepp::tc::observe::FunctionRecord run_pass(std::string_view text, pepp::tc::Pass pass,
                                                  std::initializer_list<pepp::tc::Pass> earlier = {
                                                      pepp::tc::Pass::BuildSSA}) {
  pepp::tc::ssa::Module module;
  pepp::tc::support::SourceFileTable sources;
  parse_function(text, module, sources);
  auto log = run_module_pass(module, sources, pass, earlier);
  return std::move(log.runs.back().functions[0]);
}

// Returns one of the record's counters, failing the test if no pass set this counter or a later one.
template <typename Counter> u64 counter_value(const pepp::tc::observe::FunctionRecord &record, Counter counter) {
  const auto index = std::to_underlying(counter);
  REQUIRE(index < record.counters.size());
  return record.counters[index];
}
