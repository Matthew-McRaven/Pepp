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

#include "core/ds/dynamic_bitset.hpp"
#include <algorithm>
#include <catch.hpp>
#include <ranges>
#include <stdexcept>
#include <vector>

TEST_CASE("DynamicBitset", "[scope:core][scope:core.ds][kind:unit][arch:*][!throws]") {
  using pepp::bts::DynamicBitset;

  // Bits 63 and 64 straddle a word boundary. Word 2 stays zero to exercise the skip.
  DynamicBitset lhs(200), rhs(200);
  lhs.set(0).set(63).set(64).set(199);
  rhs.set(63).set(100);
  CHECK(lhs.size() == 200);
  CHECK(lhs.count() == 4);
  CHECK(lhs.test(64));
  CHECK(!lhs.test(65));
  CHECK(std::ranges::equal(lhs.set_bits(), std::vector<std::size_t>{0, 63, 64, 199}));
  CHECK(std::ranges::empty(DynamicBitset(200).set_bits()));
  CHECK(lhs != rhs);

  DynamicBitset intersection = lhs, union_bits = lhs, difference = lhs;
  intersection &= rhs;
  union_bits |= rhs;
  difference.reset(rhs);
  CHECK(intersection == DynamicBitset(200).set(63));
  CHECK(std::ranges::equal(union_bits.set_bits(), std::vector<std::size_t>{0, 63, 64, 100, 199}));
  CHECK(difference == DynamicBitset(200).set(0).set(64).set(199));
  CHECK(difference.reset(199).count() == 2);

  CHECK_THROWS_AS(lhs.set(200), std::out_of_range);
  CHECK_THROWS_AS(lhs |= DynamicBitset(199), std::logic_error);
}
