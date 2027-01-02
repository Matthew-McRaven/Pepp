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

#include "core/ds/sliding_window.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <stdexcept>
#include <vector>
#include "core/integers.h"

TEST_CASE("SlidingWindow", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  pepp::bts::SlidingWindow<u32> window(3);
  CHECK(window.size() == 0);

  window.push(0x100);
  window.push(0x200);
  CHECK(window.size() == 2);
  CHECK(std::ranges::equal(window.newest_first(), std::vector<u32>{0x200, 0x100}));

  window.push(0x300);
  window.push(0x400);
  CHECK(window.size() == 3);
  CHECK(std::ranges::equal(window.newest_first(), std::vector<u32>{0x400, 0x300, 0x200}));

  window.clear();
  window.push(0x500);
  CHECK(std::ranges::equal(window.newest_first(), std::vector<u32>{0x500}));

  CHECK_THROWS_AS(pepp::bts::SlidingWindow<u32>(0), std::invalid_argument);
}
