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

TEST_CASE("Source file table", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::support;
  SECTION("an added file is retrievable by ID and name") {
    SourceFileTable table;
    auto text = std::make_shared<const std::string>("int x;");
    auto id = table.add("a.c", text);
    CHECK(id);
    CHECK(table.name(id) == "a.c");
    CHECK(table.contents(id) == text);
    CHECK(table.find("a.c") == id);
    CHECK(!table.find("b.c"));
  }
  SECTION("adding a name twice returns the first ID") {
    SourceFileTable table;
    auto first = table.add("a.h", std::make_shared<const std::string>("one"));
    auto second = table.add("a.h", std::make_shared<const std::string>("two"));
    CHECK(first == second);
    CHECK(*table.contents(first) == "one");
    CHECK(table.size() == 1);
  }
  SECTION("appending a held name keeps both contents and find still returns the first ID") {
    SourceFileTable table;
    auto first = table.add("<paste>", std::make_shared<const std::string>("one"));
    auto second = table.append("<paste>", std::make_shared<const std::string>("two"));
    CHECK(first != second);
    CHECK(*table.contents(first) == "one");
    CHECK(*table.contents(second) == "two");
    CHECK(table.find("<paste>") == first);
  }
  SECTION("distinct files get distinct valid IDs") {
    SourceFileTable table;
    auto a = table.add("a.c", std::make_shared<const std::string>());
    auto b = table.add("b.c", std::make_shared<const std::string>());
    CHECK(a != b);
    CHECK(!SourceFileID());
  }
}
