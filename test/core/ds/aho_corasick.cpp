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

#include "core/ds/aho_corasick.hpp"
#include <catch.hpp>
#include <string_view>
#include <vector>
#include "core/math/bitmanip/strings.hpp"

TEST_CASE("AhoCorasick", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using pepp::bts::AhoCorasick;
  AhoCorasick ac;
  CHECK(ac.empty());
  const auto add = [&](std::string_view sequence, i64 value) { ac.add(bits::as_u8_span(sequence), value); };
  add("she", 1);
  add("he", 3);
  add("he", 2);
  add("he", 1);
  add("hers", 4);
  add(std::string_view("\0*", 2), 5);
  ac.compile();

  const auto values_after = [&](std::string_view text) {
    i32 state = AhoCorasick::root;
    for (const u8 byte : bits::as_u8_span(text)) state = ac.next_state(state, byte);
    const auto values = ac.values(state);
    return std::vector<i64>(values.begin(), values.end());
  };
  // "she" ends with "he", so both match, and their shared value 1 appears once.
  CHECK(values_after("she") == std::vector<i64>{1, 2, 3});
  // next_state() must fall back from "she" to "he" to reach "hers".
  CHECK(values_after("shers") == std::vector<i64>{4});
  CHECK(values_after(std::string_view("a\0*", 3)) == std::vector<i64>{5});
  CHECK(values_after("sh").empty());
}
