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
#include "passlogmodel.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <span>
#include <string>
#include <string_view>
#include "core/compile/ir_tac/pass_manager.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"

namespace {
using namespace pepp::tc;

struct RowText {
  std::string name, value, change, time;
};

QList<QStandardItem *> make_row(const RowText &text) {
  QList<QStandardItem *> ret;
  for (const auto &column : {text.name, text.value, text.change, text.time})
    ret.append(new QStandardItem(QString::fromStdString(column)));
  return ret;
}

// Adds a row for each counter that is nonzero before or after the pass.
void add_counters(QStandardItem &parent, Pass pass, std::span<const u64> counters, std::span<const u64> previous) {
  for (u32 i = 0; i < counters.size(); ++i) {
    // Each pass's own counters start at zero, so only the shared IL counters have a previous value.
    const bool has_previous = i < tac::first_pass_counter && i < previous.size();
    const u64 before = has_previous ? previous[i] : 0;
    if (counters[i] == 0 && before == 0) continue;
    const auto change = static_cast<i64>(counters[i]) - static_cast<i64>(before);
    RowText text{.name = std::string(tac::counter_name(pass, i)), .value = std::to_string(counters[i])};
    if (has_previous) text.change = change == 0 ? "0" : fmt::format("{:+}", change);
    parent.appendRow(make_row(text));
  }
}

// Returns the function's counters, or an empty span if the run lacks the function.
std::span<const u64> find_counters(const remarks::PassRun &run, std::string_view function) {
  const auto found = std::ranges::find(run.functions, function, &remarks::FunctionRecord::name);
  if (found == run.functions.end()) return {};
  return found->counters;
}

QList<QStandardItem *> make_pass_row(const remarks::PassRun &run, const remarks::PassRun &previous) {
  RowText text{.name = std::string(to_string(run.pass))};
  if (run.duration) text.time = fmt::format("{:.1f} µs", static_cast<double>(run.duration->count()) / 1000);
  const auto ret = make_row(text);
  add_counters(*ret.front(), run.pass, run.counters, previous.counters);
  for (const auto &function : run.functions) {
    const auto row = make_row({.name = fmt::format("@{}{}", function.name, function.changed ? " (changed)" : "")});
    add_counters(*row.front(), run.pass, function.counters, find_counters(previous, function.name));
    for (const auto &remark : function.remarks)
      row.front()->appendRow(make_row({.name = to_string(remark, tac::remark_info(run.pass, remark.name))}));
    ret.front()->appendRow(row);
  }
  return ret;
}

} // namespace

PassLogModel::PassLogModel(QObject *parent) : QStandardItemModel(parent) {
  setHorizontalHeaderLabels({tr("Name"), tr("Value"), tr("Change"), tr("Time")});
}

void PassLogModel::setLog(const remarks::PassLog &log) {
  // clear() would also remove the header.
  removeRows(0, rowCount());
  const remarks::PassRun no_run{};
  const auto *previous = &no_run;
  for (const auto &run : log.runs) {
    appendRow(make_pass_row(run, *previous));
    previous = &run;
  }
}
