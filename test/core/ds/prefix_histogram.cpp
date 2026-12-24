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

#include "core/ds/prefix_histogram.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "core/ds/sliding_window.hpp"
#include "core/integers.h"

TEST_CASE("PrefixHistogram", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  pepp::PrefixHistogram<u32> histogram;
  histogram.add(std::vector<u32>{0x100, 0x400});
  histogram.add(std::vector<u32>{0x100, 0x400});
  histogram.add(std::vector<u32>{0x100, 0x300});
  histogram.add(std::vector<u32>{0x100, 0x200});

  CHECK(histogram.sequences(1) == std::vector<pepp::PrefixHistogram<u32>::Sequence>{{{0x100}, 4}});
  CHECK(histogram.sequences(2) == std::vector<pepp::PrefixHistogram<u32>::Sequence>{
                                      {{0x100, 0x400}, 2}, {{0x100, 0x200}, 1}, {{0x100, 0x300}, 1}});
  CHECK(histogram.sequences(0).empty());
  CHECK(histogram.sequences(3).empty());
}

TEST_CASE("PrefixHistogram counts the prefixes of a SlidingWindow", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  pepp::SlidingWindow<u32> window(3);
  pepp::PrefixHistogram<u32> histogram;
  for (const u32 value : {1, 2, 1, 2, 1}) {
    window.push(value);
    histogram.add(window.newest_first());
  }

  // Sequences are newest first, so {2, 1} counts a 1 pushed before a 2.
  CHECK(histogram.sequences(2) == std::vector<pepp::PrefixHistogram<u32>::Sequence>{{{1, 2}, 2}, {{2, 1}, 2}});
  CHECK(histogram.sequences(3) == std::vector<pepp::PrefixHistogram<u32>::Sequence>{{{1, 2, 1}, 2}, {{2, 1, 2}, 1}});
}
