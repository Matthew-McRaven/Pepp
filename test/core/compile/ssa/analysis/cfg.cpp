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
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/builder.hpp"

TEST_CASE("IL control-flow graph", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;

  Module module;
  pepp::tc::support::SourceFileTable sources;
  const Function &fn = parse_function(R"(define @f(%x: i16) {
^start:
  brif 0, ^left, ^right
^dead:
  jump ^join
^left:
  switch %x, ^join, [1: ^join, 2: ^join]
^right:
  brif 0, ^join, ^join
^join:
  ret
}
)",
                                      module, sources);
  Block *start = find_block(fn, module, "start");
  Block *dead = find_block(fn, module, "dead");
  Block *left = find_block(fn, module, "left");
  Block *right = find_block(fn, module, "right");
  Block *join = find_block(fn, module, "join");

  const ControlFlowGraph cfg(fn);
  CHECK(cfg.rpo == std::vector{start, right, left, join});
  CHECK(cfg.rpo_number(join) == 3u);
  CHECK(!cfg.is_reachable(dead));
  CHECK(cfg.preds(start).empty());
  CHECK(std::ranges::equal(cfg.preds(left), std::array{start}));
  CHECK(std::ranges::equal(cfg.preds(right), std::array{start}));
  // preds() lists a predecessor once, even if several of its edges enter ^join.
  CHECK(std::ranges::equal(cfg.preds(join), std::array{dead, left, right}));

  Function empty;
  CHECK(ControlFlowGraph(empty).rpo.empty());

  // The IL parser rejects an undefined block, so only a Builder can leave a jump target unplaced.
  Function dangling;
  Builder dangling_builder(dangling);
  Block *entry = dangling_builder.new_block({});
  Block *unplaced = dangling_builder.new_block({});
  dangling_builder.switch_to_block(entry);
  dangling_builder.place_jump({JumpOp::Jump, {}, {BlockCall{unplaced}}});
  CHECK_THROWS_AS(ControlFlowGraph{dangling}, std::logic_error);
}
