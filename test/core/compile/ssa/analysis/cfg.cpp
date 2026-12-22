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

#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <stdexcept>
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL control-flow graph", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;

  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block({});
  Block *dead = builder.new_block({});
  Block *left = builder.new_block({});
  Block *right = builder.new_block({});
  Block *join = builder.new_block({});
  builder.switch_to_block(start);
  builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{left}, BlockCall{right}}});
  builder.switch_to_block(dead);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{join}}});
  // preds() reports join once for left, which switches to it three times, and once for right, which branches twice.
  builder.switch_to_block(left);
  builder.place_jump({JumpOp::Switch, zero_con, {BlockCall{join}, BlockCall{join}, BlockCall{join}}, {1, 2}});
  builder.switch_to_block(right);
  builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{join}, BlockCall{join}}});
  builder.switch_to_block(join);
  builder.place_jump({JumpOp::Ret});

  const ControlFlowGraph cfg(fn);
  CHECK(cfg.rpo == std::vector{start, right, left, join});
  CHECK(cfg.rpo_number(join) == 3u);
  CHECK(!cfg.is_reachable(dead));
  CHECK(cfg.preds(start).empty());
  CHECK(std::ranges::equal(cfg.preds(left), std::array{start}));
  CHECK(std::ranges::equal(cfg.preds(right), std::array{start}));
  CHECK(std::ranges::equal(cfg.preds(join), std::array{dead, left, right}));

  Function empty;
  CHECK(ControlFlowGraph(empty).rpo.empty());

  // The IL reader rejects an undefined block, so only a Builder can leave a jump target unplaced.
  Function dangling;
  Builder dangling_builder(dangling);
  Block *entry = dangling_builder.new_block({});
  Block *unplaced = dangling_builder.new_block({});
  dangling_builder.switch_to_block(entry);
  dangling_builder.place_jump({JumpOp::Jump, {}, {BlockCall{unplaced}}});
  CHECK_THROWS_AS(ControlFlowGraph{dangling}, std::logic_error);
}
