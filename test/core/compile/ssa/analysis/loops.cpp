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
#include "../parse_function.hpp"

TEST_CASE("IL loops", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Two nested loops. The inner loop has two back edges, and an unreachable block jumps into it.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  const Function &fn = parse_function(R"(define @f() {
^start:
  jump ^outer
^outer:
  brif 0, ^inner, ^done
^inner:
  brif 0, ^body, ^latch
^body:
  brif 0, ^inner, ^tail
^tail:
  jump ^inner
^latch:
  jump ^outer
^done:
  ret
^dead:
  jump ^inner
}
)",
                                      module, sources);
  const Block *start = find_block(fn, module, "start");
  const Block *outer = find_block(fn, module, "outer");
  const Block *inner = find_block(fn, module, "inner");
  const Block *body = find_block(fn, module, "body");
  const Block *tail = find_block(fn, module, "tail");
  const Block *latch = find_block(fn, module, "latch");
  const Block *done = find_block(fn, module, "done");
  const Block *dead = find_block(fn, module, "dead");

  const LoopInfo loops(fn, ControlFlowGraph(fn));
  CHECK(std::ranges::equal(loops.blocks(outer), std::array{outer, inner, body, tail, latch}));
  CHECK(std::ranges::equal(loops.blocks(inner), std::array{inner, body, tail}));
  CHECK(loops.blocks(body).empty());
  for (const Block *block : {start, done, dead}) CHECK(loops.loop_weight(block) == 1);
  for (const Block *block : {outer, latch}) CHECK(loops.loop_weight(block) == 10);
  for (const Block *block : {inner, body, tail}) CHECK(loops.loop_weight(block) == 100);
}
