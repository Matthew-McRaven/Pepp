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

#include "../parse_function.hpp"

// A function with a diamond followed by a loop. The last block is an unreachable predecessor of the join.
struct DiamondLoop {
  pepp::tc::ssa::Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::ssa::Function &fn = parse_function(R"(define @f() {
^start:
  brif 0, ^left, ^right
^left:
  jump ^join
^right:
  jump ^join
^join:
  jump ^header
^header:
  brif 0, ^body, ^done
^body:
  jump ^header
^done:
  ret
^dead:
  jump ^join
}
)",
                                               module, sources);
  pepp::tc::ssa::Block *start = find_block(fn, module, "start");
  pepp::tc::ssa::Block *left = find_block(fn, module, "left");
  pepp::tc::ssa::Block *right = find_block(fn, module, "right");
  pepp::tc::ssa::Block *join = find_block(fn, module, "join");
  pepp::tc::ssa::Block *header = find_block(fn, module, "header");
  pepp::tc::ssa::Block *body = find_block(fn, module, "body");
  pepp::tc::ssa::Block *done = find_block(fn, module, "done");
  pepp::tc::ssa::Block *dead = find_block(fn, module, "dead");
};
