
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
#include "core/compile/symbol/value.hpp"

TEST_CASE("pepp::core symbol values", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::core::symbol;
  SECTION("Constants are truncated to their size") {
    const ConstantValue value(0x1234, 1);
    CHECK(value.value()() == 0x34);
    CHECK(value.size() == 1);
  }
  SECTION("Aliases report the properties of their target symbols") {
    Entry target("target");
    const AliasValue alias(4, &target, 1);
    CHECK(alias.type() == Type::Empty);
    target.value = std::make_shared<LocationValue>(8, 2, 0x10, Type::Code);
    CHECK(alias.value()() == 0x11);
    CHECK(alias.size() == 8);
    CHECK(alias.type() == Type::Code);
  }
}
