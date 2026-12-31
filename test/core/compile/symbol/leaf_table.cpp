/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "core/compile/symbol/leaf_table.hpp"
#include <catch/catch.hpp>
#include "core/compile/symbol/entry.hpp"

TEST_CASE("Leaf symbol tables", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::core::symbol;
  LeafTable table(2);
  SECTION("a name has one entry and is case sensitive") {
    CHECK(table.get("hello") == std::nullopt);
    CHECK(!table.exists("hello"));
    const auto entry = table.reference("hello");
    CHECK(table.reference("hello") == entry);
    CHECK(table.define("hello") == entry);
    CHECK(table.get("hello") == entry);
    CHECK(table.exists("hello"));
    CHECK(!table.exists("Hello"));
    CHECK(table.define("Hello") != entry);
  }
  SECTION("only define() changes the definition state") {
    const auto entry = table.reference("hello");
    table.reference("hello");
    CHECK(entry->state == DefinitionState::Undefined);
    table.define("hello");
    table.reference("hello");
    CHECK(entry->state == DefinitionState::Single);
    table.define("hello");
    CHECK(entry->state == DefinitionState::Multiple);
    table.define("hello");
    CHECK(entry->state == DefinitionState::Multiple);
  }
  SECTION("location counters are distinct across lines and not enumerated") {
    const auto first = table.location_counter(), second = table.location_counter();
    CHECK(first != second);
    CHECK(first->name.starts_with("<."));
    CHECK(is_location_counter(*first));
    CHECK(!first->is_undefined());
    const auto label = table.define("label");
    CHECK(!is_location_counter(*label));
    std::vector<std::shared_ptr<Entry>> symbols;
    enumerate(table, symbols);
    CHECK(symbols == std::vector{label});
  }
}
