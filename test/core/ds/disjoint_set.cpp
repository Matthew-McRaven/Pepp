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

#include "core/ds/disjoint_set.hpp"
#include <catch/catch.hpp>
#include <stdexcept>

TEST_CASE("DisjointSet", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  pepp::bts::DisjointSet sets(4);
  CHECK(sets.size() == 4);
  CHECK_FALSE(sets.same(0, 1));

  // Each unite() keeps the representative of its second number, so 2 represents all three.
  CHECK(sets.unite(0, 1));
  CHECK(sets.unite(1, 2));
  CHECK(sets.find(0) == 2);
  CHECK(sets.same(0, 2));
  CHECK_FALSE(sets.same(0, 3));

  // Closing the chain into a cycle merges nothing.
  CHECK_FALSE(sets.unite(2, 0));
  CHECK(sets.find(2) == 2);

  CHECK_THROWS_AS(sets.find(4), std::out_of_range);
}
