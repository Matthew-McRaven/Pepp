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

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::ScalarReplacementOfAggregates, IlForm::General);
}

// A body for a function with the 4-byte locals %s and %t, and the counts expected from it.
struct Row {
  std::string_view body;
  u64 slots_split = 0, blits_split = 0;
};
} // namespace

TEST_CASE("IL scalar replacement of aggregates chooses the locals to split",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      // promote rejects the store through %c, so sroa splits %s.
      {.body = "%c = copy %s : (i16) -> i16 store %v, %c : (i16, i16) -> ()", .slots_split = 1},
      // The blit from %s to %t carries the field of %t back to %s.
      {.body = "blit %p, %s {size = 4} : (i16, i16) -> () blit %s, %t {size = 4} : (i16, i16) -> () "
               "%t2 = add %t, 2 : (i16, i16) -> i16 store %v, %t2 : (i16, i16) -> ()",
       .slots_split = 2,
       .blits_split = 2},
      // The field of %u reaches %t on the second round over the blits.
      {.body = "%u = alloc 4 {align = 2} : (i16) -> i16 blit %s, %t {size = 4} : (i16, i16) -> () "
               "blit %u, %s {size = 4} : (i16, i16) -> () %u2 = add %u, 2 : (i16, i16) -> i16 "
               "store %v, %u2 : (i16, i16) -> ()",
       .slots_split = 3,
       .blits_split = 2},
      // sroa leaves %s, loaded only at its own address, for promote.
      {.body = "%x = load %s : (i16) -> i16"},
      // Adding to %o before its alloc makes %o escape.
      {.body = "%a = add %o, 2 : (i16, i16) -> i16 %o = alloc 4 {align = 2} : (i16) -> i16 "
               "store %v, %o : (i16, i16) -> () store %v, %a : (i16, i16) -> ()"},
      {.body = "store 3, %s : (i32, i16) -> () %s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> ()"},
      // The blit ends inside the field at byte 2.
      {.body = "store %v, %s : (i16, i16) -> () %s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () "
               "blit %s, %p {size = 3} : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () call @by(%s) : (i16 {byval = "
               "!pair}) -> ()"},
      {.body = "store %v, %s : (i16, i16) -> () %a = add %s, 4 : (i16, i16) -> i16 "
               "store %v, %a : (i16, i16) -> ()"},
      {.body = "store %v, %s : (i16, i16) -> () %a = sub %s, 2 : (i16, i16) -> i16 "
               "store %v, %a : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 %x = load %s2 {volatile} : (i16) -> i16"},
      // A blit adds no field, so %s has none.
      {.body = "blit %p, %s {size = 4} : (i16, i16) -> () blit %s, %p {size = 4} : (i16, i16) -> ()"},
      {.body = "%s2 = add %s, 2 : (i16, i16) -> i16 store %v, %s2 : (i16, i16) -> () brif %v, ^returned, ^exit "
               "^returned: ret %s ^exit:"},
  };
  for (const Row &row : rows) {
    INFO(row.body);
    const std::string text = "!pair = { i16, i16 } define @f(%v: i16, %p: i16) -> !pair { ^start: "
                             "%s = alloc 4 {align = 2} : (i16) -> i16 %t = alloc 4 {align = 2} : (i16) -> i16 " +
                             std::string(row.body) + " ret %p }";
    const auto record = rewrite(text);
    CHECK(counter_value(record, SroaCounter::SlotsSplit) == row.slots_split);
    CHECK(counter_value(record, SroaCounter::BlitsSplit) == row.blits_split);
  }
}

TEST_CASE("IL scalar replacement of aggregates splits blits", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // The blit to %b gives %b the fields of %a. No instruction stores the i16 at byte 8 of %a, so %b receives undef.
  // The blit to %whole ends inside a gap. The byval argument stops the split of %whole, so the pass adds offsets to it.
  // The pass copies %a into %c as the i32 loaded from %c, not as the f32 stored to %a.
  const auto record = rewrite(R"(!bytes = { [12 x i8] }
define @fields(%f: f32, %v: i16) -> i32 {
^start:
  %a = alloc 12 {align = 2} : (i16) -> i16  %b = alloc 12 {align = 2} : (i16) -> i16
  %whole = alloc 12 {align = 2} : (i16) -> i16  %c = alloc 4 {align = 2} : (i16) -> i16
  store %f, %a : (f32, i16) -> ()
  %a4 = add %a, 4 : (i16, i16) -> i16  store.i8 %v, %a4 : (i16, i16) -> ()  %n = load.u8 %a4 : (i16) -> i16
  %a8 = add %a, 8 : (i16, i16) -> i16  %u = load %a8 : (i16) -> i16
  blit %a, %b {size = 12} : (i16, i16) -> ()
  blit %b, %whole {size = 7} : (i16, i16) -> ()  call @by(%whole) : (i16 {byval = !bytes}) -> ()
  blit %a, %c {size = 4} : (i16, i16) -> ()  %x = load %c : (i16) -> i32
  ret %x
}
)");
  CHECK(*record.text == R"(define @fields(%f: f32, %v: i16) -> i32 {
^start:
  %a = alloc 4 {align = 2} : (i16) -> i16
  %a.1 = alloc 1 {align = 1} : (i16) -> i16
  %a.2 = alloc 3 {align = 1} : (i16) -> i16
  %a.3 = alloc 2 {align = 2} : (i16) -> i16
  %a.4 = alloc 2 {align = 1} : (i16) -> i16
  nop : () -> ()
  %b = alloc 4 {align = 2} : (i16) -> i16
  %b.1 = alloc 1 {align = 1} : (i16) -> i16
  %b.2 = alloc 3 {align = 1} : (i16) -> i16
  %b.3 = alloc 2 {align = 2} : (i16) -> i16
  %b.4 = alloc 2 {align = 1} : (i16) -> i16
  nop : () -> ()
  %whole = alloc 12 {align = 2} : (i16) -> i16
  %c = alloc 4 {align = 2} : (i16) -> i16
  nop : () -> ()
  store %f, %a : (f32, i16) -> ()
  nop : () -> ()
  store.i8 %v, %a.1 : (i16, i16) -> ()
  %n = load.u8 %a.1 : (i16) -> i16
  nop : () -> ()
  %u = copy undef : (i16) -> i16
  %0 = load %a : (i16) -> f32
  store %0, %b : (f32, i16) -> ()
  %1 = load.u8 %a.1 : (i16) -> i16
  store.i8 %1, %b.1 : (i16, i16) -> ()
  blit %a.2, %b.2 {size = 3} : (i16, i16) -> ()
  %2 = copy undef : (i16) -> i16
  store %2, %b.3 : (i16, i16) -> ()
  blit %a.4, %b.4 {size = 2} : (i16, i16) -> ()
  %3 = load %b : (i16) -> f32
  store %3, %whole : (f32, i16) -> ()
  %4 = load.u8 %b.1 : (i16) -> i16
  %5 = add %whole, 4 : (i16, i16) -> i16
  store.i8 %4, %5 : (i16, i16) -> ()
  %6 = add %whole, 5 : (i16, i16) -> i16
  blit %b.2, %6 {size = 2} : (i16, i16) -> ()
  call @by(%whole) : (i16 {byval = !bytes}) -> ()
  %7 = load %a : (i16) -> i32
  store %7, %c : (i32, i16) -> ()
  %x = load %c : (i16) -> i32
  ret %x
}
)");
  CHECK(counter_value(record, SroaCounter::SlotsSplit) == 3);
  CHECK(counter_value(record, SroaCounter::BlitsSplit) == 3);
}
