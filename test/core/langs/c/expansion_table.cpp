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
#include <catch/catch.hpp>
#include "core/langs/c/expansion_table.hpp"

TEST_CASE("C ExpansionTable chains", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  ExpansionTable table;
  const auto outer = table.add({.line = 1, .macro_name = 10});
  const auto middle = table.add({.line = 2, .parent = outer, .macro_name = 11});
  const auto inner = table.add({.line = 3, .parent = middle, .macro_name = 12});

  CHECK(outer.valid());
  CHECK(table.at(inner).parent == middle);
  CHECK(table.at(middle).parent == outer);
  CHECK(!table.at(outer).parent.valid());
  CHECK(table.root(inner) == outer);
  CHECK(table.root(middle) == outer);
  CHECK(table.root(outer) == outer);

  table.clear();
  CHECK(table.add({}).value == 1);
}
