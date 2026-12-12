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

#include "core/compile/diagnostic/diagnostic_table.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <iterator>
#include <string>
#include <vector>

TEST_CASE("Diagnostic table", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::support;
  SourceFileTable files;
  const auto a = files.find_or_add("a.c");
  const auto b = files.find_or_add("b.h");

  DiagnosticTable table;
  table.add_message(SourceLocation{b, Location(1, 0)}, "b1", Severity::Error);
  table.add_message(SourceLocation{a, Location(5, 0)}, "a5", Severity::Warning);
  table.add_message(Location(3, 0), "none3", Severity::Error);
  table.add_message(SourceLocation{a, Location(2, 0)}, "a2", Severity::Error);

  std::vector<std::string> order;
  for (const auto &[where, diagnostic] : table) order.push_back(diagnostic.message);
  // File-less diagnostics sort before every file.
  CHECK(order == std::vector<std::string>{"none3", "a2", "a5", "b1"});
  CHECK(table.count(Severity::Error) == 3);

  const auto [lower, upper] = table.overlapping_interval(LocationInterval(Location(0, 0), Location(9, 0)));
  REQUIRE(lower != upper);
  CHECK(lower->second.message == "none3");
  CHECK(std::next(lower) == upper);

  table.add_message(SourceLocation{a, Location(7, 0)}, "with notes", Severity::Error,
                    {{SourceLocation{b, Location(0, 0)}, "first"}, {SourceLocation{a, Location(1, 0)}, "second"}});
  const auto found =
      std::ranges::find_if(table, [](const auto &entry) { return entry.second.message == "with notes"; });
  REQUIRE(found != table.end());
  const auto &noted = found->second;
  REQUIRE(noted.notes.size() == 2);
  CHECK(noted.notes[0].message == "first");
  CHECK(noted.notes[0].where.file == b);
  CHECK(noted.notes[1].message == "second");
  CHECK(std::ranges::count_if(table, [](const auto &entry) { return !entry.second.notes.empty(); }) == 1);
}
