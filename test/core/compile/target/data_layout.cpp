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

#include "core/compile/target/data_layout.hpp"
#include <catch/catch.hpp>

TEST_CASE("Data layout lookup by target name", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;

  const auto pep10_layout = find_data_layout("pep10");
  const auto rv32_layout = find_data_layout("rv32");
  REQUIRE(pep10_layout.has_value());
  REQUIRE(rv32_layout.has_value());
  CHECK(data_layout_name(*pep10_layout) == "pep10");
  CHECK(data_layout_name(*rv32_layout) == "rv32");
  CHECK(find_data_layout("rv32imc").has_value());
  CHECK_FALSE(find_data_layout("rv32e").has_value());
}
