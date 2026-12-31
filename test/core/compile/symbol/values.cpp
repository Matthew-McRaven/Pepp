
/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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

#include <catch.hpp>
#include "core/compile/symbol/entry.hpp"

TEST_CASE("pepp::core symbol values", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::core::symbol;
  Entry target("target"), alias("alias");
  SECTION("Constants are truncated to their size") {
    target.value = Constant{0x1234, 1};
    CHECK(numeric_value(target) == 0x34);
    CHECK(target.is_constant());
  }
  SECTION("Aliases have the value of their target symbols") {
    alias.value = Alias{&target, -0x20};
    CHECK(numeric_value(alias) == 0);
    CHECK(location_of(alias) == nullptr);
    target.value = Location{.section = 0, .address = 0x10, .size = 8, .is_code = true};
    CHECK(numeric_value(alias) == 0xFFFF'FFF0);
    CHECK(location_of(alias) == location_of(target));
    target.value = Constant{0x21, 1};
    CHECK(numeric_value(alias) == 1);
    CHECK(alias.is_constant());
  }
}
