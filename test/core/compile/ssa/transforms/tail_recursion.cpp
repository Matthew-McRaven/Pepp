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

#include "core/compile/ir_ssa/transforms/tail_recursion.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL tail recursion elimination", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  const auto rewrite = [](std::string_view text) { return run_pass(text, pepp::tc::Pass::TailRecursionElimination); };
  const auto eliminated = [&](std::string_view text) {
    return counter_value(rewrite(text), TailRecursionCounter::TailCallsEliminated);
  };

  // %slot stays in the start block, since an alloc in the loop would no longer be static.
  const auto sum = rewrite(R"(define @sum(%n: i16, %total: i16) -> i16 {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  store %n, %slot : (i16, i16) -> ()
  %done = cmp.eq %n, 0 : (i16, i16) -> i16
  brif %done, ^base, ^step

^base:
  ret %total

^step:
  %v = load %slot : (i16) -> i16
  %m = sub %n, 1 : (i16, i16) -> i16
  %t = add %total, %v : (i16, i16) -> i16
  %r = call @sum(%m, %t) : (i16, i16) -> i16
  ret %r
}
)");
  CHECK(*sum.text == R"(define @sum(%n: i16, %total: i16) -> i16 {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  jump ^start.1(%n, %total)

^start.1(%n.1: i16, %total.1: i16):
  store %n.1, %slot : (i16, i16) -> ()
  %done = cmp.eq %n.1, 0 : (i16, i16) -> i16
  brif %done, ^base, ^step

^base:
  ret %total.1

^step:
  %v = load %slot : (i16) -> i16
  %m = sub %n.1, 1 : (i16, i16) -> i16
  %t = add %total.1, %v : (i16, i16) -> i16
  nop : () -> ()
  jump ^start.1(%m, %t)
}
)");
  CHECK(counter_value(sum, TailRecursionCounter::TailCallsEliminated) == 1);

  // ^one returns its call's result through ^inner and ^join. Jumping to the header instead leaves ^inner unreachable.
  const auto walk = rewrite(R"(define @walk(%n: i16) -> i16 {
^start:
  %done = cmp.eq %n, 0 : (i16, i16) -> i16
  brif %done, ^zero, ^step

^zero:
  jump ^join(7)

^step:
  %odd = and %n, 1 : (i16, i16) -> i16
  brif %odd, ^one, ^two

^one:
  %a = sub %n, 1 : (i16, i16) -> i16
  %r = call @walk(%a) : (i16) -> i16
  jump ^inner(%r)

^two:
  %b = sub %n, 2 : (i16, i16) -> i16
  %s = call @walk(%b) : (i16) -> i16
  ret %s

^inner(%x: i16):
  jump ^join(%x)

^join(%y: i16):
  ret %y
}
)");
  CHECK(*walk.text == R"(define @walk(%n: i16) -> i16 {
^start:
  jump ^start.1(%n)

^start.1(%n.1: i16):
  %done = cmp.eq %n.1, 0 : (i16, i16) -> i16
  brif %done, ^zero, ^step

^zero:
  jump ^join(7)

^step:
  %odd = and %n.1, 1 : (i16, i16) -> i16
  brif %odd, ^one, ^two

^one:
  %a = sub %n.1, 1 : (i16, i16) -> i16
  nop : () -> ()
  jump ^start.1(%a)

^two:
  %b = sub %n.1, 2 : (i16, i16) -> i16
  nop : () -> ()
  jump ^start.1(%b)

^join(%y: i16):
  ret %y
}
)");
  CHECK(counter_value(walk, TailRecursionCounter::TailCallsEliminated) == 2);

  // A tail call in the start block moves to the header, and the pass eliminates it there.
  CHECK(eliminated(R"(define @spin(%n: i16) {
^start:
  %m = sub %n, 1 : (i16, i16) -> i16
  call @spin(%m) : (i16) -> ()
  ret
}
)") == 1);

  // The pass keeps every call. ^work adds to the result, ^other returns %n instead, ^signature passes a signed
  // argument, ^cycle never reaches a ret, and ^join returns %y while %x receives the result of the call in ^pair.
  CHECK(eliminated(R"(define @keeps(%n: i16) -> i16 {
^start:
  switch %n, ^work, [1: ^other, 2: ^signature, 3: ^cycle, 4: ^pair]

^work:
  %a = call @keeps(%n) : (i16) -> i16
  %a1 = add %a, 1 : (i16, i16) -> i16
  ret %a1

^other:
  %b = call @keeps(%n) : (i16) -> i16
  ret %n

^signature:
  %c = call @keeps(%n) : (s16) -> i16
  ret %c

^cycle:
  %d = call @keeps(%n) : (i16) -> i16
  jump ^empty

^empty:
  jump ^empty

^pair:
  %e = call @keeps(%n) : (i16) -> i16
  jump ^join(%e, %n)

^join(%x: i16, %y: i16):
  ret %y
}
)") == 0);

  // Every function here makes a tail call which cannot become a jump.
  for (const std::string_view text : {
           R"(declare @note(i16)
define @escapes(%n: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16
  call @note(%s) : (i16) -> ()
  %r = call @escapes(%n) : (i16) -> i16
  ret %r
}
)",
           R"(!pair = {i16, i16}
define @byval(%p: i16 {byval = !pair}) -> i16 {
^start:
  %r = call @byval(%p) : (i16 {byval = !pair}) -> i16
  ret %r
}
)",
           R"(!pair = {i16, i16}
define @aggregate(%n: i16) -> !pair {
^start:
  %r = call @aggregate(%n) : (i16) -> !pair
  ret %r
}
)",
           R"(define common @common(%n: i16) -> i16 {
^start:
  %r = call @common(%n) : (i16) -> i16
  ret %r
}
)",
           R"(define @dynamic(%n: i16) -> i16 {
^start:
  %s = alloc %n {align = 2} : (i16) -> i16
  %r = call @dynamic(%n) : (i16) -> i16
  ret %r
}
)"}) {
    CAPTURE(text);
    CHECK(eliminated(text) == 0);
  }
}
