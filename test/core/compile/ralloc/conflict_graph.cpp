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

#include "core/compile/ralloc/conflict_graph.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <stdexcept>
#include <vector>
#include "../ssa/parse_function.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"

TEST_CASE("Conflict graph", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;

  const auto build_conflicts = [](const ssa::Function &fn) {
    const ssa::InstructionLiveness liveness(fn, ssa::Liveness(fn, ssa::ControlFlowGraph(fn)));
    return ralloc::build_conflict_graph(fn, ralloc::build_instruction_cfg(fn), liveness);
  };

  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = add %a, %b : (i16, i16) -> i16
  %u = copy 1 : (i16) -> i16
  %v = copy 2 : (i16) -> i16
  %unread = copy 3 : (i16) -> i16
  %w = add %u, %v : (i16, i16) -> i16
  %u = copy 4 : (i16) -> i16
  %x = add %s, %w : (i16, i16) -> i16
  ret %x
}
)",
                                           module, sources);
  const ralloc::ConflictGraph conflicts = build_conflicts(fn);

  // The parser assigns TmpIDs in order of first appearance. Nothing reads %unread (TmpID 6), so it has no variable.
  using ssa::TmpID;
  CHECK(conflicts.tmps == std::vector<TmpID>{TmpID{1}, TmpID{2}, TmpID{3}, TmpID{4}, TmpID{5}, TmpID{7}, TmpID{8}});

  // %a, %b, %s, %u, %v, %w and %x are variables 0 to 6.
  const std::vector<std::vector<u32>> alive{{0, 1, 2},    {2, 3},    {2, 3, 4}, {2, 3, 4},
                                            {2, 3, 4, 5}, {2, 3, 5}, {2, 5, 6}, {6}};
  for (u32 vertex = 0; vertex < alive.size(); ++vertex)
    CHECK(std::ranges::equal(conflicts.alive.successors(vertex), alive[vertex]));

  // %a and %b conflict on entry. %u conflicts with %w at its second write, which nothing reads.
  const std::vector<std::vector<u32>> neighbors{{1}, {0}, {3, 4, 5}, {2, 4, 5}, {2, 3}, {2, 3}, {}};
  REQUIRE(conflicts.graph.size() == neighbors.size());
  for (u32 variable = 0; variable < neighbors.size(); ++variable)
    CHECK(std::ranges::equal(conflicts.graph.neighbors(variable), neighbors[variable]));

  // The comparison in ^test's brif keeps %l and %d live from their writes.
  ssa::Module cmp_module;
  const ssa::Function &cmp_fn = parse_function(R"(define @f() {
^start:
  %l = copy 1 : (i16) -> i16
  %d = copy 2 : (i16) -> i16
  jump ^test

^test:
  brif cmp.slt %l, %d : (i16, i16), ^end, ^end

^end:
  ret
}
)",
                                               cmp_module, sources);
  const ralloc::ConflictGraph cmp_conflicts = build_conflicts(cmp_fn);
  CHECK(std::ranges::equal(cmp_conflicts.alive.successors(3), std::vector<u32>{0, 1}));
  CHECK(std::ranges::equal(cmp_conflicts.graph.neighbors(0), std::vector<u32>{1}));

  // The live ranges of %t in ^then and ^else are not connected.
  ssa::Module split_module;
  const ssa::Function &split = parse_function(R"(define @f(%c: i16) -> i16 {
^start:
  brif %c, ^then, ^else

^then:
  %t = copy 1 : (i16) -> i16
  ret %t

^else:
  %t = copy 2 : (i16) -> i16
  ret %t
}
)",
                                              split_module, sources);
  CHECK_THROWS_AS(build_conflicts(split), std::logic_error);
}
