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

#include "core/formats/dwarf/line_table.hpp"
#include <catch.hpp>
#include <vector>

using namespace pepp::bts;

TEST_CASE("DWARF line table lookups", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  // Line 2 shares an address with line 3, so it is not found. Line 3 appears again after a gap, and section 2 overlaps
  // the addresses of section 1.
  const LineTable table({{1, 1, 0x0, 0x3}, {2, 1, 0x3, 0x3}, {3, 1, 0x3, 0x6}, {4, 2, 0x0, 0x2}, {3, 1, 0x10, 0x12}});
  const auto line_at = [&](u16 section, u64 address) {
    const auto *range = table.find_address(section, address);
    return range ? range->line : 0;
  };
  CHECK(line_at(1, 0x0) == 1);
  CHECK(line_at(1, 0x2) == 1);
  CHECK(line_at(1, 0x3) == 3);
  CHECK(line_at(1, 0x6) == 0);
  CHECK(line_at(1, 0x11) == 3);
  CHECK(line_at(2, 0x1) == 4);
  CHECK(line_at(3, 0x0) == 0);
  const auto threes = table.find_line(3);
  CHECK(std::vector<LineRange>(threes.begin(), threes.end()) ==
        std::vector<LineRange>{{3, 1, 0x3, 0x6}, {3, 1, 0x10, 0x12}});
  CHECK(table.find_line(9).empty());
}
