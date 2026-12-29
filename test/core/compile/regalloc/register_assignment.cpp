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

#include "core/compile/regalloc/register_assignment.hpp"
#include <catch/catch.hpp>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>
#include "../ssa/parse_function.hpp"
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"

TEST_CASE("Register assignment", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  using regalloc::RegisterID;

  ssa::Module module;
  support::SourceFileTable sources;
  // The loop and the if-else give the tree join nodes. Placing ^next before ^then makes a later leaf reuse a list
  // consumed by a join.
  const ssa::Function &fn = parse_function(R"(define @f(%n: i16, %k: i16) -> i16 {
^start:
  %sum = copy 0 : (i16) -> i16
  %i = copy 0 : (i16) -> i16
  jump ^loop

^loop:
  %more = cmp.slt %i, %n : (i16, i16) -> i16
  brif %more, ^body, ^done

^body:
  %odd = and %i, 1 : (i16, i16) -> i16
  brif %odd, ^then, ^else

^next:
  %i = add %i, 1 : (i16, i16) -> i16
  jump ^loop

^then:
  %sum = add %sum, %k : (i16, i16) -> i16
  jump ^next

^else:
  %sum = sub %sum, %i : (i16, i16) -> i16
  jump ^next

^done:
  ret %sum
}
)",
                                           module, sources);
  const regalloc::InstructionCFG cfg = regalloc::build_instruction_cfg(fn);
  const ssa::ControlFlowGraph flow(fn);
  const regalloc::InstructionLiveness liveness(fn, ssa::Liveness(fn, flow));
  const ssa::UseDefLists use_defs(fn);
  const ssa::BaseOffsets base_offsets(fn, flow, use_defs);
  const regalloc::ConflictGraph conflicts =
      regalloc::build_conflict_graph(fn, cfg, liveness, base_offsets, use_defs, 2);
  REQUIRE(conflicts.tmps.size() == 6);

  // Costs 1 for each operand or result in memory. Rejects a second operand in register 2, to imitate operand rules like
  // Pep/10's.
  const auto cost = [&](u32 vertex, std::span<const RegisterID> registers) {
    const ssa::ProgramPoint point = cfg.points[vertex];
    float ret = 0;
    const auto count = [&](ssa::Ref ref) {
      if (ref.is_tmp() && !registers[ref.index]) ret += 1;
    };
    if (const ssa::Ins *ins = point.ins()) {
      if (ins->args[1].is_tmp() && registers[ins->args[1].index] == RegisterID{2})
        return std::numeric_limits<float>::infinity();
      for (const ssa::Ref ref : {ins->to, ins->args[0], ins->args[1]}) count(ref);
    } else count(point.block->terminator.arg);
    return ret;
  };

  const auto shares_register = [&](std::span<const RegisterID> registers) {
    bool ret = false;
    for (u32 variable = 0; variable < conflicts.tmps.size(); ++variable) {
      const RegisterID id = registers[conflicts.tmps[variable].value];
      for (const u32 other : conflicts.graph.neighbors(variable))
        ret |= id && id == registers[conflicts.tmps[other].value];
    }
    return ret;
  };
  const auto total_cost = [&](std::span<const RegisterID> registers) {
    float ret = 0;
    for (u32 vertex = 0; vertex < cfg.points.size(); ++vertex) ret += cost(vertex, registers);
    return ret;
  };

  // Try all 3^6 ways to put the 6 variables in memory or one of the 2 registers.
  regalloc::RegisterAssignment cheapest{{}, std::numeric_limits<float>::infinity()};
  for (u32 choice = 0; choice < 729; ++choice) {
    std::vector<RegisterID> registers(fn.tmps.size());
    for (u32 variable = 0, digits = choice; variable < conflicts.tmps.size(); ++variable, digits /= 3)
      registers[conflicts.tmps[variable].value] = RegisterID{static_cast<u8>(digits % 3)};
    if (shares_register(registers)) continue;
    const float total = total_cost(registers);
    if (total < cheapest.cost) cheapest = {registers, total};
  }

  // Only one choice costs 6, so the found registers must equal the cheapest ones.
  CHECK(cheapest.cost == 6);
  const regalloc::RegisterAssignment found = regalloc::assign_registers(fn, cfg, conflicts, 2, cost);
  CHECK(found.optimal);
  CHECK(found.cost == cheapest.cost);
  CHECK(found.registers == cheapest.registers);

  // With a limit of 1, assign_registers() drops candidates but must still return a valid assignment.
  const regalloc::RegisterAssignment bounded = regalloc::assign_registers(fn, cfg, conflicts, 2, cost, 1);
  CHECK_FALSE(bounded.optimal);
  CHECK_FALSE(shares_register(bounded.registers));
  CHECK(std::isfinite(bounded.cost));
  CHECK(bounded.cost == total_cost(bounded.registers));

  const auto reject = [](u32, std::span<const RegisterID>) { return std::numeric_limits<float>::infinity(); };
  CHECK_THROWS_AS(regalloc::assign_registers(fn, cfg, conflicts, 2, reject), std::logic_error);
}
