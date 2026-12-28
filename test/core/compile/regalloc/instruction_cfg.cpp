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

#include "core/compile/regalloc/instruction_cfg.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <vector>
#include "../ssa/parse_function.hpp"

TEST_CASE("Instruction control flow graph", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;

  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%c: i32) -> i32 {
^start:
  %i = copy 0 : (i32) -> i32
  jump ^loop

^loop:
  %i = add %i, 1 : (i32, i32) -> i32
  brif %i, ^empty, ^empty

^empty:
  jump ^latch

^latch:
  brif %c, ^loop, ^done

^done:
  ret %i
}
)",
                                           module, sources);
  const regalloc::InstructionCFG cfg = regalloc::build_instruction_cfg(fn);

  // The successors of each vertex. ^loop starts at vertex 2, and ^done is vertex 6.
  const std::vector<std::vector<u32>> expected{{1}, {2}, {3}, {4, 4}, {5}, {2, 6}, {}};
  REQUIRE(cfg.graph.size() == expected.size());
  REQUIRE(cfg.points.size() == expected.size());
  for (u32 vertex = 0; vertex < expected.size(); ++vertex)
    CHECK(std::ranges::equal(cfg.graph.successors(vertex), expected[vertex]));

  const ssa::Block *loop = fn.blocks[1];
  CHECK(cfg.points[2] == ssa::ProgramPoint{loop, 0});
  CHECK(cfg.points[3] == ssa::ProgramPoint{loop, 1});
}
