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

#include "core/compile/ir_ssa/transforms/build_tac.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../parse_function.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL TAC construction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Parses one function, runs build_tac() on it, and returns its printed text.
  const auto rewrite = [](std::string_view text) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    build_tac(fn);
    CHECK(verify(fn, module).empty());
    CHECK(verify_tac(fn, module).empty());
    return to_string(fn, module, sources);
  };

  // Covers all three places for copies. They go at the end of ^start, at the top of ^done, which only the brif enters
  // once ^dead is removed, and in a new block on the edge from the brif back to ^loop.
  CHECK(rewrite(R"(define @f(%n: i32) -> i32 {
^start:
  jump ^loop(0, %n)

^loop(%i: i32, %k: i32):
  nop : () -> ()
  %j = add %i, %k : (i32, i32) -> i32
  brif %j, ^loop(%j, %k), ^done(%j)

^done(%r: i32):
  ret %r

^dead:
  jump ^done(0)
}
)") == R"(define @f(%n: i32) -> i32 {
^start:
  %i = copy 0 : (i32) -> i32
  %k = copy %n : (i32) -> i32
  jump ^loop

^loop:
  %j = add %i, %k : (i32, i32) -> i32
  brif %j, ^loop.1, ^done

^done:
  %r = copy %j : (i32) -> i32
  ret %r

^loop.1:
  %i = copy %j : (i32) -> i32
  jump ^loop
}
)");

  // The two brif targets are separate edges into ^join, and the two switch cases are separate edges into ^other. A
  // switch with only a default gets no copy ahead of it.
  CHECK(rewrite(R"(define @g(%c: i32) -> i32 {
^start:
  brif %c, ^join(1), ^join(2)

^join(%v: i32):
  switch %v, ^done, [1: ^other(10), 2: ^other(20)]

^other(%w: i32):
  switch %w, ^last(%w), []

^last(%y: i32):
  ret %y

^done:
  ret 0
}
)") == R"(define @g(%c: i32) -> i32 {
^start:
  brif %c, ^join.1, ^join.2

^join:
  switch %v, ^done, [1: ^other.1, 2: ^other.2]

^other:
  switch %w, ^last, []

^last:
  %y = copy %w : (i32) -> i32
  ret %y

^done:
  ret 0

^join.1:
  %v = copy 1 : (i32) -> i32
  jump ^join

^join.2:
  %v = copy 2 : (i32) -> i32
  jump ^join

^other.1:
  %w = copy 10 : (i32) -> i32
  jump ^other

^other.2:
  %w = copy 20 : (i32) -> i32
  jump ^other
}
)");
}
