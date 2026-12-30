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

#include "core/compile/regalloc/conflict_graph.hpp"
#include <algorithm>
#include <catch/catch.hpp>
#include <stdexcept>
#include <vector>
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/liveness.hpp"
#include "parse_function.hpp"

TEST_CASE("Conflict graph", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;

  const auto build_conflicts = [](const tac::Function &fn) {
    const tac::ControlFlowGraph cfg(fn);
    const regalloc::InstructionLiveness liveness(fn, tac::Liveness(fn, cfg));
    const tac::UseDefLists use_defs(fn);
    const tac::BaseOffsets base_offsets(fn, cfg, use_defs);
    return regalloc::build_conflict_graph(fn, regalloc::build_instruction_cfg(fn), liveness, base_offsets, use_defs, 2);
  };

  tac::Module module;
  support::SourceFileTable sources;
  const tac::Function &fn = parse_function(R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = add %a, %b : (i16, i16) -> i16
  %u = copy 1 : (i16) -> i16
  %v = copy 2 : (i16) -> i16
  %unread = copy 3 : (i16) -> i16
  %w = add %u, %v : (i16, i16) -> i16
  %u = copy 4 : (i16) -> i16
  %x = add %s, %w : (i16, i16) -> i16
  %arr = alloc 4 {align = 2} : (i16) -> i16
  %p = add %arr, 2 : (i16, i16) -> i16
  store %x, %p : (i16, i16) -> ()
  ret %x
}
)",
                                           module, sources);
  const regalloc::ConflictGraph conflicts = build_conflicts(fn);

  // The parser assigns TmpIDs in order of first appearance. Nothing reads %unread (TmpID 6), and %v (TmpID 5), %arr
  // and %p (TmpIDs 9 and 10) have BaseOffsets entries, so none of the four has a variable.
  using tac::TmpID;
  CHECK(conflicts.tmps == std::vector<TmpID>{TmpID{1}, TmpID{2}, TmpID{3}, TmpID{4}, TmpID{7}, TmpID{8}});

  // %a, %b, %s, %u, %w and %x are variables 0 to 5.
  const std::vector<std::vector<u32>> alive{{0, 1, 2}, {2, 3}, {2, 3}, {2, 3}, {2, 3, 4}, {2, 3, 4},
                                            {2, 4, 5}, {5},    {5},    {5},    {5}};
  for (u32 vertex = 0; vertex < alive.size(); ++vertex)
    CHECK(std::ranges::equal(conflicts.alive.successors(vertex), alive[vertex]));

  // %a and %b conflict on entry. %u conflicts with %w at its second write, which nothing reads.
  const std::vector<std::vector<u32>> neighbors{{1}, {0}, {3, 4}, {2, 4}, {2, 3}, {}};
  REQUIRE(conflicts.graph.size() == neighbors.size());
  for (u32 variable = 0; variable < neighbors.size(); ++variable)
    CHECK(std::ranges::equal(conflicts.graph.neighbors(variable), neighbors[variable]));

  // %l and %d are loads, since constants would have no variables. The comparison in ^test's brif keeps both live from
  // their writes.
  tac::Module cmp_module;
  const tac::Function &cmp_fn = parse_function(R"(form out_of_ssa
define @f() {
^start:
  %l = load 2 : (i16) -> i16
  %d = load 4 : (i16) -> i16
  jump ^test

^test:
  brif cmp.slt %l, %d : (i16, i16), ^end, ^end

^end:
  ret
}
)",
                                               cmp_module, sources);
  const regalloc::ConflictGraph cmp_conflicts = build_conflicts(cmp_fn);
  CHECK(std::ranges::equal(cmp_conflicts.alive.successors(3), std::vector<u32>{0, 1}));
  CHECK(std::ranges::equal(cmp_conflicts.graph.neighbors(0), std::vector<u32>{1}));

  // Wide temporaries have no variables, so pass them directly. %a, %b, %s and %t are TmpIDs 1 to 4, listed with %s
  // first. %b dies at the instruction writing %s, and %s and %a die at the one writing %t.
  tac::Module wide_module;
  const tac::Function &wide = parse_function(R"(define @f(%a: i32, %b: i32) -> i32 {
^start:
  %s = add %a, %b : (i32, i32) -> i32
  %t = add %s, %a : (i32, i32) -> i32
  ret %t
}
)",
                                             wide_module, sources);
  const tac::ControlFlowGraph wide_flow(wide);
  const auto wide_graph = regalloc::build_tmp_conflict_graph(
      wide, regalloc::build_instruction_cfg(wide), regalloc::InstructionLiveness(wide, tac::Liveness(wide, wide_flow)),
      std::vector<TmpID>{TmpID{3}, TmpID{1}, TmpID{2}, TmpID{4}});
  const std::vector<std::vector<u32>> wide_neighbors{{1}, {0, 2}, {1}, {}};
  for (u32 position = 0; position < wide_neighbors.size(); ++position)
    CHECK(std::ranges::equal(wide_graph.neighbors(position), wide_neighbors[position]));

  // The live ranges of %t in ^then and ^else are not connected.
  tac::Module split_module;
  const tac::Function &split = parse_function(R"(define @f(%c: i16) -> i16 {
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

TEST_CASE("Conflict graph of block parameters", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using tac::TmpID;
  // %a, %x, %y and %n are TmpIDs 1 to 4. The parameters conflict with each other and with %a, live through the loop.
  tac::Module module;
  support::SourceFileTable sources;
  const tac::Function &fn = parse_function(R"(target rv32
form machine_ssa
define @f(i32) {
^start:
  %a = copy $a0 : (i32) -> i32
  jump ^loop(1, 2)

^loop(%x: i32, %y: i32):
  %n = add %x, %y : (i32, i32) -> i32
  $a0 = copy %n : (i32) -> i32
  brif %a, ^loop(%n, 3), ^done

^done:
  ret
}
)",
                                           module, sources);
  const tac::ControlFlowGraph flow(fn);
  const std::vector<TmpID> tmps{TmpID{1}, TmpID{2}, TmpID{3}, TmpID{4}};
  const auto graph = regalloc::build_tmp_conflict_graph(
      fn, regalloc::build_instruction_cfg(fn), regalloc::InstructionLiveness(fn, tac::Liveness(fn, flow)), tmps);
  const std::vector<std::vector<u32>> neighbors{{1, 2, 3}, {0, 2}, {0, 1}, {0}};
  for (u32 position = 0; position < neighbors.size(); ++position)
    CHECK(std::ranges::equal(graph.neighbors(position), neighbors[position]));
  // The back edge copies %n to %x.
  const auto hints = regalloc::find_copy_hints(fn, tac::LoopInfo(fn, flow), tmps);
  CHECK(hints == std::vector<std::vector<u32>>{{}, {3}, {}, {1}});
}
