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
#include <algorithm>
#include <catch/catch.hpp>
#include <iterator>
#include <vector>
#include "core/ds/sliding_window.hpp"
#include "core/integers.h"

static_assert(std::forward_iterator<pepp::bts::PrefixHistogram<u32>::ElementsIterator>);

namespace {
struct SequenceCount {
  std::vector<u32> elements;
  u64 count;
  bool operator==(const SequenceCount &) const = default;
};

std::vector<SequenceCount> copy_sequences(const pepp::bts::PrefixHistogram<u32> &histogram, u32 length) {
  std::vector<SequenceCount> ret;
  for (const auto sequence : histogram.sequences(length)) {
    SequenceCount copy{{}, sequence.count()};
    std::ranges::copy(sequence.elements(), std::back_inserter(copy.elements));
    ret.push_back(copy);
  }
  return ret;
}
} // namespace

TEST_CASE("PrefixHistogram", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  pepp::bts::PrefixHistogram<u32> histogram;
  histogram.add(std::vector<u32>{0x100, 0x400});
  histogram.add(std::vector<u32>{0x100, 0x400});
  histogram.add(std::vector<u32>{0x100, 0x300});
  histogram.add(std::vector<u32>{0x100, 0x200});

  CHECK(copy_sequences(histogram, 1) == std::vector<SequenceCount>{{{0x100}, 4}});
  CHECK(copy_sequences(histogram, 2) ==
        std::vector<SequenceCount>{{{0x400, 0x100}, 2}, {{0x300, 0x100}, 1}, {{0x200, 0x100}, 1}});
  CHECK(histogram.sequences(0).empty());
  CHECK(histogram.sequences(3).empty());
  CHECK(histogram.total_count(2) == 4);
  CHECK(histogram.total_count(3) == 0);
}

TEST_CASE("PrefixHistogram counts the prefixes of a SlidingWindow", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  pepp::bts::SlidingWindow<u32> window(3);
  pepp::bts::PrefixHistogram<u32> histogram;
  for (const u32 value : {1, 2, 1, 2, 1}) {
    window.push(value);
    histogram.add(window.newest_first());
  }

  // newest_first() and elements() each reverse the order, so the expected values are in push order.
  CHECK(copy_sequences(histogram, 2) == std::vector<SequenceCount>{{{1, 2}, 2}, {{2, 1}, 2}});
  CHECK(copy_sequences(histogram, 3) == std::vector<SequenceCount>{{{1, 2, 1}, 2}, {{2, 1, 2}, 1}});
}
