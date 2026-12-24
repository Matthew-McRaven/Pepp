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
#include "core/compile/ir_ssa/pass_context.hpp"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/source/source_table.hpp"

namespace pepp::tc::ssa {
namespace {

void add_pass_counters(std::vector<u64> &into, const std::vector<u64> &pass_counters) {
  into.resize(std::max(into.size(), first_pass_counter + pass_counters.size()));
  for (std::size_t i = 0; i < pass_counters.size(); ++i) into[first_pass_counter + i] += pass_counters[i];
}

} // namespace

PassContext::PassContext(const support::SourceFileTable &sources, std::vector<Pass> remark_passes)
    : _sources(sources), _remark_passes(std::move(remark_passes)) {}

void PassContext::start_pass(Pass pass) {
  _keeps_remarks = std::ranges::contains(_remark_passes, pass);
  _entries.clear();
}

void PassContext::count(const Function &fn, u32 counter, u64 amount) {
  if (counter < first_pass_counter) throw std::logic_error("PassContext: a pass cannot update a shared counter");
  auto &counters = _entries[&fn].counters;
  const std::size_t index = counter - first_pass_counter;
  if (index >= counters.size()) counters.resize(index + 1);
  counters[index] += amount;
}

void PassContext::remark(const Function &fn, observe::RemarkType type, std::string name, std::string message,
                         SourceLocationID location) {
  if (!_keeps_remarks)
    throw std::logic_error("PassContext: called remark() although keeps_remarks() is false");
  observe::Remark remark{.type = type, .name = std::move(name), .message = std::move(message)};
  if (location && location.value < fn.locations.size()) {
    const auto &at = fn.locations[location.value];
    remark.location = observe::RemarkLocation{std::string(_sources.name(at.file)), at.physical_line()};
  }
  _entries[&fn].remarks.push_back(std::move(remark));
}

void PassContext::finish_pass(observe::PassRun &run, const Module &module) {
  if (run.functions.size() != module.functions.size())
    throw std::logic_error("PassContext: the run and the module list different numbers of functions");
  for (std::size_t i = 0; i < module.functions.size(); ++i) {
    const auto found = _entries.find(module.functions[i].get());
    if (found == _entries.end()) continue;
    const auto &counters = found->second.counters;
    if (!counters.empty() && counter_name(run.pass, static_cast<u32>(first_pass_counter + counters.size() - 1)).empty())
      throw std::logic_error("PassContext: the pass used a counter without a name");
    auto &record = run.functions[i];
    add_pass_counters(record.counters, counters);
    add_pass_counters(run.counters, counters);
    std::ranges::move(found->second.remarks, std::back_inserter(record.remarks));
  }
  _entries.clear();
  _keeps_remarks = false;
}

} // namespace pepp::tc::ssa
