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
#include <stdexcept>
#include <variant>
#include "core/langs/c/expansion_table.hpp"

TEST_CASE("C ExpansionTable chains", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  ExpansionTable table;
  const auto outer = table.add(MacroExpansion{});
  const auto prior = table.add(MacroExpansion{});
  const auto middle = table.add(ArgumentExpansion{.parent = outer, .prior_expansion = prior});
  const auto inner = table.add(MacroExpansion{.parent = middle});

  CHECK(outer);
  CHECK(std::get<MacroExpansion>(table.at(inner)).parent == middle);
  CHECK(std::get<ArgumentExpansion>(table.at(middle)).parent == outer);
  CHECK(std::get<ArgumentExpansion>(table.at(middle)).prior_expansion == prior);
  CHECK(!std::get<MacroExpansion>(table.at(outer)).parent);
  CHECK(table.root(inner) == outer);
  CHECK(table.root(middle) == outer);
  CHECK(table.root(outer) == outer);

  table.clear();
  CHECK(table.add(MacroExpansion{}).value == 1);
}

TEST_CASE("C ExpansionTable rejects invalid IDs",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::c;
  ExpansionTable table;
  const auto id = table.add(MacroExpansion{});
  table.clear();

  CHECK_THROWS_AS(table.at({}), std::out_of_range);
  CHECK_THROWS_AS(table.at(id), std::out_of_range);
}
