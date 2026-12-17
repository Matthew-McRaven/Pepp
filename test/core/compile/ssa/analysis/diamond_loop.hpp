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

#include "core/compile/ssa/builder.hpp"

// A function with a diamond followed by a loop. The last block is an unreachable predecessor of the join.
struct DiamondLoop {
  DiamondLoop() {
    using namespace pepp::tc::ssa;
    Builder builder(fn);
    for (Block **block : {&start, &left, &right, &join, &header, &body, &done, &dead}) *block = builder.new_block({});
    builder.place_jump(start, {JumpOp::Brif, zero_con, {BlockCall{left}, BlockCall{right}}});
    builder.place_jump(left, {JumpOp::Jump, {}, {BlockCall{join}}});
    builder.place_jump(right, {JumpOp::Jump, {}, {BlockCall{join}}});
    builder.place_jump(join, {JumpOp::Jump, {}, {BlockCall{header}}});
    builder.place_jump(header, {JumpOp::Brif, zero_con, {BlockCall{body}, BlockCall{done}}});
    builder.place_jump(body, {JumpOp::Jump, {}, {BlockCall{header}}});
    builder.place_jump(done, {JumpOp::Ret});
    builder.place_jump(dead, {JumpOp::Jump, {}, {BlockCall{join}}});
  }

  pepp::tc::ssa::Function fn;
  pepp::tc::ssa::Block *start, *left, *right, *join, *header, *body, *done, *dead;
};
