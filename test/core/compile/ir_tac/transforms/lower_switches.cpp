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
#include <string>
#include "../run_pass.hpp"
#include "core/compile/ir_tac/interpret/interpreter.hpp"

TEST_CASE("IL switch lowering", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::tac;

  const std::string input = "compile/ir_tac/transforms/cases/lower_switches.pept";
  Module module, lowered;
  pepp::tc::support::SourceFileTable sources, lowered_sources;
  parse_module(case_files::read(input), module, sources);
  CHECK(run(module, "main").value().value == 1827);
  run_case(input, lowered, lowered_sources);
  CHECK(run(lowered, "main").value().value == 1827);
}
