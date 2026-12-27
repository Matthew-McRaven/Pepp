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

#include "core/compile/ir_ssa/transforms/simplify_cfg.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL CFG simplification", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  const auto rewrite = [](std::string_view text) { return run_pass(text, pepp::tc::Pass::SimplifyCFG); };

  // Removing ^dead leaves ^next with one incoming edge. The add merged into ^start keeps its location, and the new copy
  // has none.
  CHECK(*rewrite(R"(define @f(%x: i32) -> i32 {
^start:
  %y = add %x, 1 : (i32, i32) -> i32
  jump ^next(5)

^next(%p: i32):
  %z = add %y, %p {loc = ["f.c", 3, 5]} : (i32, i32) -> i32
  ret %z

^dead:
  jump ^next(7)
}
)")
             .text == R"(define @f(%x: i32) -> i32 {
^start:
  %y = add %x, 1 : (i32, i32) -> i32
  %p = copy 5 : (i32) -> i32
  %z = add %y, %p {loc = ["f.c", 3, 5]} : (i32, i32) -> i32
  ret %z
}
)");

  // Merges a chain of blocks with one incoming edge each, and a latch into its loop header.
  const auto record = rewrite(R"(define @g(%c: i32) {
^start:
  jump ^a(%c)

^a(%p: i32):
  jump ^b

^b:
  brif %p, ^loop, ^done

^loop:
  jump ^latch

^latch:
  jump ^loop

^done:
  ret
}
)");
  CHECK(*record.text == R"(define @g(%c: i32) {
^start:
  %p = copy %c : (i32) -> i32
  brif %p, ^loop, ^done

^loop:
  jump ^loop

^done:
  ret
}
)");
  CHECK(counter_value(record, SimplifyCFGCounter::BlockParamsRemoved) == 1);
  CHECK(counter_value(record, SimplifyCFGCounter::BlocksMerged) == 3);
}
