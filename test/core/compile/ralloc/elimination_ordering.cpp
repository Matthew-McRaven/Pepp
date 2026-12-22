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

#include "core/compile/ralloc/elimination_ordering.hpp"
#include <array>
#include <catch/catch.hpp>
#include <utility>
#include <vector>

TEST_CASE("Thorup elimination ordering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using pepp::tc::ralloc::thorup_elimination_ordering;

  // An if-else inside a loop.
  const std::array<std::pair<u32, u32>, 8> if_in_loop{{{0, 1}, {1, 2}, {1, 6}, {2, 3}, {2, 4}, {3, 5}, {4, 5}, {5, 1}}};
  CHECK(thorup_elimination_ordering({7, if_in_loop}) == std::vector<u32>{0, 3, 4, 2, 5, 1, 6});

  // A while inside a do-while. Unlike the first graph's, this ordering depends on both sets of maximal chains.
  const std::array<std::pair<u32, u32>, 7> nested_loops{{{0, 1}, {1, 2}, {1, 4}, {2, 3}, {3, 1}, {4, 0}, {4, 5}}};
  CHECK(thorup_elimination_ordering({6, nested_loops}) == std::vector<u32>{2, 3, 1, 0, 4, 5});

  CHECK(thorup_elimination_ordering({}).empty());
}
