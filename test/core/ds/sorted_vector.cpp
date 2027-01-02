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

#include "core/ds/sorted_vector.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "core/integers.h"

TEST_CASE("Sorted vector", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;
  std::vector<u32> values{5, 2, 9, 5, 2};
  sort_unique(values);
  CHECK(values == std::vector<u32>{2, 5, 9});
  for (const u32 value : {1, 5, 11}) insert_sorted_unique(values, value);
  CHECK(values == std::vector<u32>{1, 2, 5, 9, 11});
  for (const u32 value : {0, 5, 12}) insert_sorted(values, value);
  CHECK(values == std::vector<u32>{0, 1, 2, 5, 5, 9, 11, 12});
}
