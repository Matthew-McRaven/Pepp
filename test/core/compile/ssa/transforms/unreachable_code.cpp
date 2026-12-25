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

#include "core/compile/ir_ssa/transforms/unreachable_code.hpp"
#include <catch/catch.hpp>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL unreachable block removal", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block({});
  Block *dead = builder.new_block({});
  Block *done = builder.new_block({});
  builder.switch_to_block(start);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{done}}});
  builder.switch_to_block(dead);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{done}}});
  builder.switch_to_block(done);
  builder.place_jump({JumpOp::Ret});

  remove_unreachable_blocks(fn);
  CHECK(fn.blocks == std::vector{start, done});
  CHECK(done->id == 1);
}
