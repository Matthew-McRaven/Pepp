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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/compile/ir_ssa/transforms/global_code_motion.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL global code motion", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc::ssa;

  const auto rewrite = [](std::string_view text) { return run_pass(text, pepp::tc::Pass::GlobalCodeMotion); };

  // The pass sinks %sunk into ^then above its store, hoists %hoisted out of the loop, and clears both source locations.
  // A store reads %both above its definition, so %both moves up within ^then and keeps its source location. The pass
  // also removes %lone, %lone.addr, and %unused with its argument on all three edges into ^join.
  const auto record = rewrite(R"(define @f(%p: i16, %x: i16) -> i16 {
^start:
  %sunk = mul %x, 3 {loc = ["f.c", 2, 1]} : (i16, i16) -> i16
  %lone.addr = add %p, 4 : (i16, i16) -> i16
  %lone = load %lone.addr : (i16) -> i16
  jump ^loop(0)

^loop(%i: i16):
  %hoisted = add %x, 7 {loc = ["f.c", 3, 1]} : (i16, i16) -> i16
  %i.1 = add %i, %hoisted {loc = ["f.c", 4, 1]} : (i16, i16) -> i16
  %more = cmp.slt %i.1, 100 : (i16, i16) -> i16
  brif %more, ^loop(%i.1), ^end

^end:
  brif %x, ^then, ^join(%x, %i.1)

^then:
  store %sunk, %p : (i16, i16) -> ()
  store %both, %p : (i16, i16) -> ()
  %both = add %x, 9 {loc = ["f.c", 5, 1]} : (i16, i16) -> i16
  brif %x, ^join(1, %sunk), ^join(2, %both)

^join(%unused: i16, %r: i16):
  ret %r
}
)");
  CHECK(*record.text == R"(define @f(%p: i16, %x: i16) -> i16 {
^start:
  %hoisted = add %x, 7 : (i16, i16) -> i16
  jump ^loop(0)

^loop(%i: i16):
  %i.1 = add %i, %hoisted {loc = ["f.c", 4, 1]} : (i16, i16) -> i16
  %more = cmp.slt %i.1, 100 : (i16, i16) -> i16
  brif %more, ^loop(%i.1), ^end

^end:
  brif %x, ^then, ^join(%i.1)

^then:
  %sunk = mul %x, 3 : (i16, i16) -> i16
  store %sunk, %p : (i16, i16) -> ()
  %both = add %x, 9 {loc = ["f.c", 5, 1]} : (i16, i16) -> i16
  store %both, %p : (i16, i16) -> ()
  brif %x, ^join(%sunk), ^join(%both)

^join(%r: i16):
  ret %r
}
)");
  CHECK(counter_value(record, GlobalCodeMotionCounter::InstructionsMoved) == 2);
  CHECK(counter_value(record, GlobalCodeMotionCounter::InstructionsRemoved) == 2);
  CHECK(counter_value(record, GlobalCodeMotionCounter::BlockParamsRemoved) == 1);

  // The back edge passes %i.1 to the unused %unread before the used %i.
  const auto unused = rewrite(R"(define @unused(%p: i16, %n: i16) {
^start:
  %wasted = mul %n, 3 : (i16, i16) -> i16
  jump ^loop(%wasted, 0, 0)

^loop(%unread: i16, %i: i16, %spin: i16):
  %lone.addr = add %p, 4 : (i16, i16) -> i16
  %lone = load %lone.addr : (i16) -> i16
  %vol.addr = add %p, 2 : (i16, i16) -> i16
  %vol = load %vol.addr {volatile} : (i16) -> i16
  store %i, %p : (i16, i16) -> ()
  %spin.1 = add %spin, 1 : (i16, i16) -> i16
  %i.1 = add %i, 1 : (i16, i16) -> i16
  brif %n, ^loop(%i.1, %i.1, %spin.1), ^done

^done:
  ret
}
)");
  CHECK(counter_value(unused, GlobalCodeMotionCounter::InstructionsRemoved) == 4);
  CHECK(counter_value(unused, GlobalCodeMotionCounter::BlockParamsRemoved) == 2);
  CHECK(unused.text->contains("brif %n, ^loop(%i.1), ^done"));

  // The store reads the result of a later load, so ordering the block would move that load above the store.
  CHECK_THROWS_WITH(rewrite(R"(define @g(%p: i16) {
^start:
  store %v, %p : (i16, i16) -> ()
  %v = load %p : (i16) -> i16
  ret
}
)"),
                    "global_code_motion: ordering a block would move one pinned instruction past another");
}
