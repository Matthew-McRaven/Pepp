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

#include "core/compile/ir_ssa/transforms/sroa.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include "../run_pass.hpp"

TEST_CASE("IL scalar replacement of aggregates", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  const auto rewrite = [](std::string_view text) {
    return run_pass(text, pepp::tc::Pass::ScalarReplacementOfAggregates, IlForm::General);
  };

  // %s has fields at bytes 0, 2 and 6, and a gap between the last two. Nothing stores to the field at byte 6. %n has
  // one field, but a store goes through a copy of its address, so sroa replaces it too.
  const auto fields = rewrite(R"(define @fields(%v: i16) -> i16 {
^start:
  %s = alloc 8 {align = 2} : (i16) -> i16
  %n = alloc 2 {align = 2} : (i16) -> i16
  %p = copy %n : (i16) -> i16
  %q = add %s, 2 : (i16, i16) -> i16
  store %v, %s : (i16, i16) -> ()
  store.i8 1, %q : (i16, i16) -> ()
  store %v, %p : (i16, i16) -> ()
  %a = load %s : (i16) -> i16
  %b = load.u8 %q : (i16) -> i16
  %r = add %s, 6 : (i16, i16) -> i16
  %c = load %r : (i16) -> i16
  %d = load %n : (i16) -> i16
  %ab = add %a, %b : (i16, i16) -> i16
  %cd = add %c, %d : (i16, i16) -> i16
  %sum = add %ab, %cd : (i16, i16) -> i16
  ret %sum
}
)");
  CHECK(*fields.text == R"(define @fields(%v: i16) -> i16 {
^start:
  %s = alloc 2 {align = 2} : (i16) -> i16
  %s.1 = alloc 1 {align = 1} : (i16) -> i16
  %s.2 = alloc 3 {align = 1} : (i16) -> i16
  %s.3 = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  %n = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  store %v, %s : (i16, i16) -> ()
  store.i8 1, %s.1 : (i16, i16) -> ()
  store %v, %n : (i16, i16) -> ()
  %a = load %s : (i16) -> i16
  %b = load.u8 %s.1 : (i16) -> i16
  nop : () -> ()
  %c = copy undef : (i16) -> i16
  %d = load %n : (i16) -> i16
  %ab = add %a, %b : (i16, i16) -> i16
  %cd = add %c, %d : (i16, i16) -> i16
  %sum = add %ab, %cd : (i16, i16) -> i16
  ret %sum
}
)");
  CHECK(counter_value(fields, SroaCounter::SlotsSplit) == 2);
  CHECK(counter_value(fields, SroaCounter::BlitsSplit) == 0);

  // The first two bytes of %s are a gap, so a smaller blit copies them from @g.
  const auto global = rewrite(R"(@g = global <{i16 0, i16 0}>
define @global() -> i16 {
^start:
  %s = alloc 4 {align = 2} : (i16) -> i16
  blit @g, %s {size = 4} : (i16, i16) -> ()
  %q = add %s, 2 : (i16, i16) -> i16
  %y = load %q : (i16) -> i16
  ret %y
}
)");
  CHECK(*global.text == R"(define @global() -> i16 {
^start:
  %s = alloc 2 {align = 1} : (i16) -> i16
  %s.1 = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  blit @g, %s {size = 2} : (i16, i16) -> ()
  %0 = add @g, 2 : (i16, i16) -> i16
  %1 = load %0 : (i16) -> i16
  store %1, %s.1 : (i16, i16) -> ()
  nop : () -> ()
  %y = load %s.1 : (i16) -> i16
  ret %y
}
)");
  CHECK(counter_value(global, SroaCounter::BlitsSplit) == 1);

  // The blit ends at the end of the gap of %a, while the gap of %b continues to byte 5.
  const auto tails = rewrite(R"(define @tails(%v: i16) -> i16 {
^start:
  %a = alloc 6 {align = 2} : (i16) -> i16
  %b = alloc 6 {align = 2} : (i16) -> i16
  store %v, %b : (i16, i16) -> ()
  blit %b, %a {size = 4} : (i16, i16) -> ()
  %a4 = add %a, 4 : (i16, i16) -> i16
  store %v, %a4 : (i16, i16) -> ()
  %x = load %a4 : (i16) -> i16
  ret %x
}
)");
  CHECK(*tails.text == R"(define @tails(%v: i16) -> i16 {
^start:
  %a = alloc 2 {align = 2} : (i16) -> i16
  %a.1 = alloc 2 {align = 1} : (i16) -> i16
  %a.2 = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  %b = alloc 2 {align = 2} : (i16) -> i16
  %b.1 = alloc 4 {align = 1} : (i16) -> i16
  nop : () -> ()
  store %v, %b : (i16, i16) -> ()
  %0 = load %b : (i16) -> i16
  store %0, %a : (i16, i16) -> ()
  blit %b.1, %a.1 {size = 2} : (i16, i16) -> ()
  nop : () -> ()
  store %v, %a.2 : (i16, i16) -> ()
  %x = load %a.2 : (i16) -> i16
  ret %x
}
)");

  // promote reports %x as read but never stored, so sroa leaves it.
  constexpr std::string_view unset_function = R"(define @unset() -> i16 {
^start:
  %x = alloc 4 {align = 2} : (i16) -> i16
  %v = load %x : (i16) -> i16
  ret %v
}
)";
  CHECK(*rewrite(unset_function).text == unset_function);

  // Only blits access %b, so it takes the fields of %a, including the f32 field. Nothing stores to byte 4 of %a, so the
  // blit to %b and the load into %x get undef for it.
  const auto carried = rewrite(R"(@g = global <{i16 0, i16 0, i16 0}>
define @carried(%f: f32) -> i16 {
^start:
  %a = alloc 6 {align = 2} : (i16) -> i16
  %b = alloc 6 {align = 2} : (i16) -> i16
  store %f, %a : (f32, i16) -> ()
  blit %a, %b {size = 6} : (i16, i16) -> ()
  blit %b, @g {size = 6} : (i16, i16) -> ()
  %a4 = add %a, 4 : (i16, i16) -> i16
  %x = load %a4 : (i16) -> i16
  ret %x
}
)");
  CHECK(*carried.text == R"(define @carried(%f: f32) -> i16 {
^start:
  %a = alloc 4 {align = 2} : (i16) -> i16
  %a.1 = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  %b = alloc 4 {align = 2} : (i16) -> i16
  %b.1 = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  store %f, %a : (f32, i16) -> ()
  %0 = load %a : (i16) -> f32
  store %0, %b : (f32, i16) -> ()
  %1 = copy undef : (i16) -> i16
  store %1, %b.1 : (i16, i16) -> ()
  %2 = load %b : (i16) -> f32
  store %2, @g : (f32, i16) -> ()
  %3 = load %b.1 : (i16) -> i16
  %4 = add @g, 4 : (i16, i16) -> i16
  store %3, %4 : (i16, i16) -> ()
  nop : () -> ()
  %x = copy undef : (i16) -> i16
  ret %x
}
)");
  CHECK(counter_value(carried, SroaCounter::SlotsSplit) == 2);
  CHECK(counter_value(carried, SroaCounter::BlitsSplit) == 2);

  // Each local stays whole. %crosses has a blit ending inside its second field, %watched a volatile load, and %opaque
  // no load or store. %ordered has an address computed before its alloc, so that address escapes.
  constexpr std::string_view whole_function =
      R"(define @whole(%i: i16, %p: i16) -> !pair {
^start:
  %early = add %ordered, 2 : (i16, i16) -> i16
  %ordered = alloc 4 {align = 2} : (i16) -> i16
  store 10, %ordered : (i16, i16) -> ()
  store 11, %early : (i16, i16) -> ()
  %escapes = alloc 4 {align = 2} : (i16) -> i16
  %indexed = alloc 4 {align = 2} : (i16) -> i16
  %overlaps = alloc 4 {align = 2} : (i16) -> i16
  %crosses = alloc 4 {align = 2} : (i16) -> i16
  %passed = alloc 4 {align = 2} : (i16) -> i16
  %beyond = alloc 4 {align = 2} : (i16) -> i16
  %watched = alloc 4 {align = 2} : (i16) -> i16
  %opaque = alloc 4 {align = 2} : (i16) -> i16
  %returned = alloc 4 {align = 2} : (i16) -> i16
  %escapes2 = add %escapes, 2 : (i16, i16) -> i16
  store 1, %escapes2 : (i16, i16) -> ()
  call @take(%escapes) : (i16) -> ()
  %at = add %indexed, %i : (i16, i16) -> i16
  store 2, %at : (i16, i16) -> ()
  store 3, %overlaps : (i32, i16) -> ()
  %overlaps2 = add %overlaps, 2 : (i16, i16) -> i16
  store 4, %overlaps2 : (i16, i16) -> ()
  store 5, %crosses : (i16, i16) -> ()
  %crosses2 = add %crosses, 2 : (i16, i16) -> i16
  store 6, %crosses2 : (i16, i16) -> ()
  blit %crosses, %p {size = 3} : (i16, i16) -> ()
  %passed2 = add %passed, 2 : (i16, i16) -> i16
  store 7, %passed2 : (i16, i16) -> ()
  call @by(%passed) : (i16 {byval = !pair}) -> ()
  %beyond4 = add %beyond, 4 : (i16, i16) -> i16
  store 8, %beyond4 : (i16, i16) -> ()
  store 9, %beyond : (i16, i16) -> ()
  %watched2 = add %watched, 2 : (i16, i16) -> i16
  %w = load %watched2 {volatile} : (i16) -> i16
  blit %p, %opaque {size = 4} : (i16, i16) -> ()
  blit %opaque, %p {size = 4} : (i16, i16) -> ()
  %returned2 = add %returned, 2 : (i16, i16) -> i16
  store %w, %returned2 : (i16, i16) -> ()
  ret %returned
}
)";
  const std::string source =
      "!pair = {i16, i16}\ndeclare @take(i16)\ndeclare @by(i16 {byval = !pair})\n" + std::string(whole_function);
  const auto whole = rewrite(source);
  CHECK(*whole.text == whole_function);
  CHECK(counter_value(whole, SroaCounter::SlotsSplit) == 0);
  CHECK(counter_value(whole, SroaCounter::BlitsSplit) == 0);
}
