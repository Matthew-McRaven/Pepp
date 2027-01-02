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

#include "core/ds/graph/strongly_connected_components.hpp"
#include <algorithm>
#include <array>
#include <catch.hpp>
#include <stdexcept>
#include <utility>

TEST_CASE("Strongly connected components", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  // The edge from 3 to 1 leads to a completed component, which the search must ignore.
  const std::array<std::pair<u32, u32>, 5> edges{{{0, 1}, {1, 2}, {2, 1}, {3, 3}, {3, 1}}};
  const auto components = pepp::bts::strongly_connected_components(pepp::bts::RaggedArray<u32>(5, edges));
  REQUIRE(components.size() == 4);
  CHECK(std::ranges::is_permutation(components[0], std::array<u32, 2>{1, 2}));
  CHECK(std::ranges::equal(components[1], std::array<u32, 1>{0}));
  CHECK(std::ranges::equal(components[2], std::array<u32, 1>{3}));
  CHECK(std::ranges::equal(components[3], std::array<u32, 1>{4}));
  // RaggedArray accepts any element, so the search must reject a successor past the last node.
  const std::array<std::pair<u32, u32>, 1> dangling{{{0, 1}}};
  CHECK_THROWS_AS(pepp::bts::strongly_connected_components(pepp::bts::RaggedArray<u32>(1, dangling)),
                  std::out_of_range);
}
