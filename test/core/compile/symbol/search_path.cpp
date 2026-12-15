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

#include "core/compile/symbol/search_path.hpp"
#include <catch/catch.hpp>
#include "core/compile/symbol/entry.hpp"

TEST_CASE("Symbol search path", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::core::symbol;
  auto pool = std::make_shared<pepp::bts::PackedStringPool>();
  SearchPath path(2, pool);
  SECTION("inner definitions shadow outer ones") {
    path.push_scope();
    auto outer = path.define("x");
    path.push_scope();
    auto inner = path.define("x");
    CHECK(outer != inner);
    CHECK(path.lookup("x") == inner);
    CHECK(path.lookup_innermost("x") == inner);
    path.pop();
    CHECK(path.lookup("x") == outer);
    CHECK(path.lookup_innermost("x") == outer);
  }
  SECTION("lookup falls through to outer scopes") {
    path.push_scope();
    auto global = path.define("g");
    path.push_scope();
    path.push_scope();
    CHECK(path.lookup("g") == global);
    CHECK(!path.lookup("missing"));
  }
  SECTION("lookup_innermost ignores outer scopes") {
    path.push_scope();
    (void)path.define("g");
    path.push_scope();
    CHECK(!path.lookup_innermost("g"));
    CHECK(path.lookup("g"));
  }
  SECTION("popping a scope discards its symbols") {
    path.push_scope();
    path.push_scope();
    (void)path.define("local");
    path.pop();
    CHECK(!path.lookup("local"));
    CHECK(path.depth() == 1);
  }
  SECTION("an existing table can join the path") {
    auto table = std::make_shared<LeafTable>(2, pool);
    auto entry = table->define("builtin");
    path.push(table);
    path.push_scope();
    CHECK(path.lookup("builtin") == entry);
  }
}
