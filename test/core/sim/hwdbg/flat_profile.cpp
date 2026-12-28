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

#include "core/sim/cores/cpu/pep/flat_profile.hpp"
#include <catch.hpp>
#include <vector>
#include "../../support/assemble.hpp"
#include "core/formats/elf/packed_input_group.hpp"

TEST_CASE("Flat profile of a Pep/10 program", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  FlatProfile profile;
  const auto add_program = [&profile](const char *source) {
    auto program = asmb_test::assemble(source);
    REQUIRE(program.elf() != nullptr);
    profile.add_program(pepp::bts::to_input_group(pepp::bts::to_input_elf(program.elf()->elf)));
  };
  add_program("a: RET\n");
  CHECK(!profile.has_debug_info());
  // `b` ends at address 2. `a` has no .SIZE.
  add_program("b: NOTA\n   RET\n.SIZE b, .-b\n   NOTA\na: RET\n");
  CHECK(profile.has_debug_info());

  // The program ends before address 4.
  const auto functions = profile.functions(std::vector<u64>{1, 1, 2, 3, 4});
  REQUIRE(functions.size() == 2);
  CHECK(functions[0] == FunctionSteps{"<unknown>", 9});
  CHECK(functions[1] == FunctionSteps{"b", 2});
}
