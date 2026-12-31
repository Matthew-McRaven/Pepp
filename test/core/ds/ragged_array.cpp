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

#include "core/ds/ragged_array.hpp"
#include <algorithm>
#include <array>
#include <catch.hpp>
#include <limits>
#include <stdexcept>
#include <utility>

TEST_CASE("RaggedArray", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  // A row must keep the order of its pairs, so separate the elements of row 2 and put them in descending order.
  const std::array<std::pair<u32, int>, 3> elements{{{2, 5}, {0, 7}, {2, 1}}};
  const pepp::bts::RaggedArray<int> rows(3, elements);
  CHECK(std::ranges::equal(rows[2], std::array{5, 1}));
  CHECK(rows.size() == 3);
  CHECK(rows[1].empty());
  CHECK_THROWS_AS(rows[3], std::out_of_range);
  CHECK_THROWS_AS(rows[std::numeric_limits<u32>::max()], std::out_of_range);
  CHECK_THROWS_AS((pepp::bts::RaggedArray<int>{2, elements}), std::out_of_range);
}
