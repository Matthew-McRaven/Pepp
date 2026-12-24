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

#include "core/compile/ir_ssa/transforms/coalesce_stack_slots.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::CoalesceStackSlots);
}

// The counts expected from a function body that uses the 4-byte slots %a and %b.
struct Row {
  std::string_view body;
  u64 stores_removed = 0, slots_fused = 0, blits_removed = 0;
};
} // namespace

TEST_CASE("IL stack slot coalescing counts", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const Row rows[] = {
      {.body = "store %v, %a : (i16, i16) -> () %x = load %a : (i16) -> i16 "
               "store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16",
       .slots_fused = 1},
      {.body = "store %v, %a : (i16, i16) -> () store %v, %b : (i16, i16) -> () "
               "%x = load %a : (i16) -> i16 %y = load %b : (i16) -> i16"},
      {.body = "store %v, %a : (i16, i16) -> ()", .stores_removed = 1},
      {.body = "store 1, %a : (i16, i16) -> () store %v, %a : (i16, i16) -> () %x = load %a : (i16) -> i16",
       .stores_removed = 1},
      // The pass keeps the first store, since the store.i8 overwrites only one of its bytes.
      {.body = "store %v, %a : (i16, i16) -> () store.i8 7, %a : (i16, i16) -> () %x = load %a : (i16) -> i16"},
      // No load reads the store of 1, but it lies inside the live range of %a, so the pass keeps it.
      {.body = "store %v, %a : (i16, i16) -> () %x = load %a : (i16) -> i16 "
               "store 1, %a : (i16, i16) -> () store %v, %a : (i16, i16) -> () %y = load %a : (i16) -> i16"},
      // The byval argument reads all of %a, but only the two stored bytes become live.
      {.body = "store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16 "
               "store %v, %a : (i16, i16) -> () call @take(%a) : (i16 {byval = !pair}) -> ()",
       .slots_fused = 1},
      // The dead blit still reads %a, so the pass keeps the store to %a.
      {.body = "store %v, %a : (i16, i16) -> () blit %a, %b {size = 2} : (i16, i16) -> ()", .stores_removed = 1},
      {.body = "store %v, %a : (i16, i16) -> () "
               "blit %a, %b {size = 4} : (i16, i16) -> () %y = load %b : (i16) -> i16",
       .slots_fused = 1,
       .blits_removed = 1},
      // Fusing %a and %b would make the blit's regions overlap partly.
      {.body = "store %v, %a : (i16, i16) -> () %p = add %b, 1 : (i16, i16) -> i16 "
               "blit %a, %p {size = 2} : (i16, i16) -> () %x = load %p : (i16) -> i16"},
      // After fusing %a and %b, the blit's regions are disjoint.
      {.body = "store %v, %a : (i16, i16) -> () %p = add %b, 2 : (i16, i16) -> i16 "
               "blit %a, %p {size = 2} : (i16, i16) -> () %x = load %p : (i16) -> i16",
       .slots_fused = 1},
      // Nothing reads the bytes copied by the blit, so it does not prevent fusing.
      {.body = "store %v, %a : (i16, i16) -> () %p = add %b, 1 : (i16, i16) -> i16 "
               "blit %a, %p {size = 2} : (i16, i16) -> () store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16",
       .stores_removed = 1,
       .slots_fused = 1},
      {.body = "store %v, %a : (i16, i16) -> () %x = load %a {volatile} : (i16) -> i16 "
               "store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16"},
      {.body = "store %v, %a : (i16, i16) -> () call @take(%a) : (i16) -> () %x = load %a : (i16) -> i16 "
               "store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16"},
      // StackLifetime skips an alloc over 64 bytes.
      {.body = "%c = alloc 65 {align = 2} : (i16) -> i16 store %v, %c : (i16, i16) -> () %x = load %c : (i16) -> i16 "
               "store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16"},
      // %a stays live through ^latch, since ^head loads it again on the next iteration.
      {.body = "store %v, %a : (i16, i16) -> () jump ^head "
               "^head: %x = load %a : (i16) -> i16 brif %x, ^latch, ^done "
               "^latch: store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16 jump ^head ^done:"},
      // %b shares the memory of %a only if reverse postorder numbers ^latch before ^done.
      {.body = "store 0, %a : (i16, i16) -> () jump ^head "
               "^head: %x = load %a : (i16) -> i16 brif %x, ^latch, ^done "
               "^latch: store %v, %a : (i16, i16) -> () jump ^head "
               "^done: store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16",
       .slots_fused = 1},
      // The loop of ^left and ^right has two entries, so the loops must come from the loop-weight-ordered graph.
      {.body = "store %v, %a : (i16, i16) -> () brif %v, ^spin, ^side ^spin: brif %v, ^spin, ^left "
               "^side: jump ^right "
               "^left: store %v, %a : (i16, i16) -> () store %v, %b : (i16, i16) -> () %y = load %b : (i16) -> i16 "
               "brif %y, ^right, ^exit "
               "^right: %r = load %a : (i16) -> i16 brif %r, ^left, ^exit ^exit:"},
  };
  for (const Row &row : rows) {
    INFO(row.body);
    const std::string text =
        "!pair = { i16, i16 } define @f(%v: i16) { ^start: %a = alloc 4 {align = 2} : (i16) -> i16 "
        "%b = alloc 4 {align = 2} : (i16) -> i16 " +
        std::string(row.body) + " ret }";
    const auto record = rewrite(text);
    CHECK(counter_value(record, CoalesceStackSlotsCounter::StoresRemoved) == row.stores_removed);
    CHECK(counter_value(record, CoalesceStackSlotsCounter::SlotsFused) == row.slots_fused);
    CHECK(counter_value(record, CoalesceStackSlotsCounter::BlitsRemoved) == row.blits_removed);
  }
}

TEST_CASE("IL stack slot coalescing fuses allocs", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto record = rewrite(R"(!pair = { i16, i16 }
define @share(%v: i16) -> !pair {
^start:
  %left = alloc 2 {align = 4} : (i16) -> i16
  %right = alloc 4 {align = 2} : (i16) -> i16
  %out = alloc 4 {align = 2} : (i16) -> i16
  brif %v, ^left, ^right
^left: store %v, %left : (i16, i16) -> () %l = load %left : (i16) -> i16 jump ^join(%l)
^right: store %v, %right : (i16, i16) -> () %r = load %right : (i16) -> i16 jump ^join(%r)
^join(%n: i16): store %v, %out : (i16, i16) -> () store %n, %out : (i16, i16) -> () ret %out
}
)");
  CHECK(*record.text == R"(define @share(%v: i16) -> !pair {
^start:
  %right = alloc 4 {align = 4} : (i16) -> i16
  nop : () -> ()
  nop : () -> ()
  brif %v, ^left, ^right

^left:
  store %v, %right : (i16, i16) -> ()
  %l = load %right : (i16) -> i16
  jump ^join(%l)

^right:
  store %v, %right : (i16, i16) -> ()
  %r = load %right : (i16) -> i16
  jump ^join(%r)

^join(%n: i16):
  nop : () -> ()
  store %n, %right : (i16, i16) -> ()
  ret %right
}
)");
}
