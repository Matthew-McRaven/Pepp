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

#include "core/compile/source/source_table.hpp"
#include <catch/catch.hpp>
#include <memory>
#include <string>

TEST_CASE("Missing source location has physical line zero", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  CHECK(pepp::tc::support::SourceLocation{}.physical_line() == 0);
}

TEST_CASE("Source file table", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::support;
  SECTION("retrieve files by ID and name") {
    SourceFileTable table;
    auto id = table.find_or_add("a.c");
    CHECK(id);
    CHECK(table.name(id) == "a.c");
    CHECK(table.find("a.c") == id);
    CHECK(table.contains(id));
    CHECK(!table.contains({}));
    CHECK(!table.contains(SourceFileID{id.value + 1}));
    CHECK(!table.find("b.c"));
    CHECK(!table.has_contents(id));
    CHECK(table.contents(id).empty());
    table.set_contents(id, "int x;");
    CHECK(table.has_contents(id));
    CHECK(table.contents(id) == "int x;");
  }
  SECTION("files begin without content") {
    SourceFileTable table;
    auto id = table.find_or_add("a.h");
    table.set_contents(id, "");
    CHECK(table.has_contents(id));
  }
  SECTION("setting contents twice keeps the first text") {
    SourceFileTable table;
    auto id = table.find_or_add("a.h");
    const auto text = std::make_shared<const std::string>("one");
    CHECK(table.set_contents(id, text));
    CHECK(!table.set_contents(id, "two"));
    CHECK(table.contents(id) == "one");
    CHECK(table.contents(id).data() == text->data());
  }
  SECTION("find_or_add adds return the same ID") {
    SourceFileTable table;
    auto first = table.find_or_add("a.h");
    table.set_contents(first, "one");
    CHECK(table.find_or_add("a.h") == first);
    CHECK(table.contents(first) == "one");
    CHECK(table.size() == 1);
  }
}
