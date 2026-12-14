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

#include <catch/catch.hpp>
#include "core/langs/c/line_table.hpp"

TEST_CASE("C line directives retain the display file when omitted", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using pepp::tc::c::LineTable;
  using pepp::tc::support::SourceFileID;

  LineTable table;
  const SourceFileID source{1};
  const SourceFileID display{2};
  table.add(source, 10, 20, display);
  table.add(source, 5, 10, {});
  table.add(source, 10, 30, {});
  table.add(source, 15, 40, {});

  const auto before_rename = table.display_location(source, 5);
  CHECK(before_rename.file == source);
  CHECK(before_rename.line == 15);
  const auto replacement = table.display_location(source, 10);
  CHECK(replacement.file == display);
  CHECK(replacement.line == 40);
  const auto later = table.display_location(source, 15);
  CHECK(later.file == display);
  CHECK(later.line == 55);
}
