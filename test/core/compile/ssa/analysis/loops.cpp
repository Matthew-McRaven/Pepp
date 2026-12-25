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

#include "core/compile/ir_ssa/analysis/loops.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL loops", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Two nested loops. The inner loop has two back edges, and an unreachable block jumps into it.
  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block({});
  Block *outer = builder.new_block({});
  Block *inner = builder.new_block({});
  Block *body = builder.new_block({});
  Block *tail = builder.new_block({});
  Block *latch = builder.new_block({});
  Block *done = builder.new_block({});
  Block *dead = builder.new_block({});
  builder.switch_to_block(start);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{outer}}});
  builder.switch_to_block(outer);
  builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{inner}, BlockCall{done}}});
  builder.switch_to_block(inner);
  builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{body}, BlockCall{latch}}});
  builder.switch_to_block(body);
  builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{inner}, BlockCall{tail}}});
  builder.switch_to_block(tail);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{inner}}});
  builder.switch_to_block(latch);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{outer}}});
  builder.switch_to_block(done);
  builder.place_jump({JumpOp::Ret});
  builder.switch_to_block(dead);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{inner}}});

  const LoopInfo loops(fn, ControlFlowGraph(fn));
  CHECK(std::ranges::equal(loops.blocks(outer), std::array{outer, inner, body, tail, latch}));
  CHECK(std::ranges::equal(loops.blocks(inner), std::array{inner, body, tail}));
  CHECK(loops.blocks(body).empty());
  for (const Block *block : {start, done, dead}) CHECK(loops.loop_weight(block) == 1);
  for (const Block *block : {outer, latch}) CHECK(loops.loop_weight(block) == 10);
  for (const Block *block : {inner, body, tail}) CHECK(loops.loop_weight(block) == 100);
}
