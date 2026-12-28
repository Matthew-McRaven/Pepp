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

#include "core/compile/regalloc/instruction_liveness.hpp"
#include <catch/catch.hpp>
#include <ranges>
#include <string>
#include <vector>
#include "../ssa/parse_function.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "fmt/ranges.h"

TEST_CASE("Instruction liveness", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc;

  // `%i = add %i, 1` comes second in ^loop, so the set after the first instruction shows %i live before the write.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%n: i32) -> i32 {
^start:
  %k = copy 7 : (i32) -> i32
  %i = copy 0 : (i32) -> i32
  jump ^loop

^loop:
  %unused = add %i, %n : (i32, i32) -> i32
  %i = add %i, 1 : (i32, i32) -> i32
  %more = cmp.slt %i, %n : (i32, i32) -> i32
  brif %more, ^loop, ^done

^done:
  ret %k
}
)",
                                           module, sources);
  const regalloc::InstructionLiveness liveness(fn, ssa::Liveness(fn, ssa::ControlFlowGraph(fn)));
  const auto names = ssa::tmp_names(fn, module);
  const auto name_of = [&](ssa::TmpID tmp) { return names[tmp.value]; };
  std::vector<std::string> live_sets;
  for (const ssa::Block *block : fn.blocks)
    for (u32 index = 0; index <= block->ins.size(); ++index) {
      const auto live = liveness.live_after({block, index}) | std::views::transform(name_of);
      live_sets.push_back(fmt::format("{}", fmt::join(live, " ")));
    }
  // The expected sets are in layout order, three for ^start, four for ^loop and one for ^done.
  CHECK(live_sets == std::vector<std::string>{"n k", "n k i", "n k i", "n k i", "n k i", "n k i more", "n k i", ""});
}
