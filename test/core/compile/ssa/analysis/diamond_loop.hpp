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
#pragma once

#include "core/compile/ir_ssa/builder.hpp"

// A function with a diamond followed by a loop. The last block is an unreachable predecessor of the join.
struct DiamondLoop {
  DiamondLoop() {
    using namespace pepp::tc::ssa;
    Builder builder(fn);
    for (Block **block : {&start, &left, &right, &join, &header, &body, &done, &dead}) *block = builder.new_block({});
    builder.switch_to_block(start);
    builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{left}, BlockCall{right}}});
    builder.switch_to_block(left);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{join}}});
    builder.switch_to_block(right);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{join}}});
    builder.switch_to_block(join);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{header}}});
    builder.switch_to_block(header);
    builder.place_jump({JumpOp::Brif, zero_con, {BlockCall{body}, BlockCall{done}}});
    builder.switch_to_block(body);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{header}}});
    builder.switch_to_block(done);
    builder.place_jump({JumpOp::Ret});
    builder.switch_to_block(dead);
    builder.place_jump({JumpOp::Jump, {}, {BlockCall{join}}});
  }

  pepp::tc::ssa::Function fn;
  pepp::tc::ssa::Block *start, *left, *right, *join, *header, *body, *done, *dead;
};
