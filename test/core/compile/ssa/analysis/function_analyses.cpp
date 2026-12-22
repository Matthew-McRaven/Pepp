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
#include "core/compile/ir_ssa/analysis/function_analyses.hpp"
#include <catch/catch.hpp>
#include <utility>
#include "./diamond_loop.hpp"

TEST_CASE("IL function analyses with recomputation", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  DiamondLoop shape;
  auto &[fn, start, left, right, join, header, body, done, dead] = shape;
  std::bitset<analysis_count> all;
  all.set();
  const auto before = compute_analyses(fn, all);
  CHECK(find_changed_analyses(before, compute_analyses(fn, all)).none());

  // Retargeting the jump of left to the header changes the immediate dominators of the join and the header.
  left->jump.targets[0] = BlockCall{header};
  std::bitset<analysis_count> only_dominators;
  only_dominators.set(std::to_underlying(Analysis::DominatorTree));
  CHECK(find_changed_analyses(before, compute_analyses(fn, only_dominators)) == only_dominators);
}
