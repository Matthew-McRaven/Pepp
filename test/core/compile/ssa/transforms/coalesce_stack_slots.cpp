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
#include <string_view>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL stack slot coalescing", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  Module module;
  pepp::tc::support::SourceFileTable sources;
  // Nothing reads %unread. The second store to %twice overwrites the first, and the store.i8 overwrites one byte of the
  // second store's value. On the next iteration, ^head reads the value stored to %carried by ^latch. No store or blit
  // writes the last two bytes of %sent, so those bytes are never live, and %twice and %carried share the memory of
  // %sent. Reverse postorder numbers ^latch before ^done, so %late also shares that memory.
  Function &fn = parse_function(R"(!pair = { i16, i16 }
define @locals(%v: i16, %n: i16) -> !pair {
^start:
  %unread = alloc 2 {align = 2} : (i16) -> i16
  %twice = alloc 2 {align = 2} : (i16) -> i16
  %sent = alloc 4 {align = 2} : (i16) -> i16
  %returned = alloc 4 {align = 2} : (i16) -> i16
  %watched = alloc 2 {align = 2} : (i16) -> i16
  %carried = alloc 2 {align = 2} : (i16) -> i16
  %late = alloc 2 {align = 2} : (i16) -> i16
  store %v, %unread : (i16, i16) -> ()
  store 1, %twice : (i16, i16) -> ()
  store %v, %twice : (i16, i16) -> ()
  store.i8 7, %twice : (i16, i16) -> ()
  blit %twice, %returned {size = 2} : (i16, i16) -> ()
  blit %twice, %unread {size = 2} : (i16, i16) -> ()
  store %v, %sent : (i16, i16) -> ()
  call @take(%sent) : (i16 {byval = !pair}) -> ()
  store %v, %watched : (i16, i16) -> ()
  %w = load %watched {volatile} : (i16) -> i16
  store 0, %carried : (i16, i16) -> ()
  jump ^head

^head:
  %old = load %carried : (i16) -> i16
  %more = cmp.slt %old, %n : (i16, i16) -> i16
  brif %more, ^latch, ^done

^latch:
  %next = add %old, 1 : (i16, i16) -> i16
  store %next, %carried : (i16, i16) -> ()
  jump ^head

^done:
  store %n, %late : (i16, i16) -> ()
  %last = load %late : (i16) -> i16
  ret %returned
}
)",
                                module, sources);
  PassContext context(sources);
  context.start_pass(pepp::tc::Pass::CoalesceStackSlots);
  coalesce_stack_slots(fn, module.layout, &context);
  CHECK(verify(fn, module).empty());
  CHECK(verify_ssa(fn, module).empty());
  CHECK(to_string(fn, module, sources) == R"(define @locals(%v: i16, %n: i16) -> !pair {
^start:
  %unread = alloc 2 {align = 2} : (i16) -> i16
  %sent = alloc 4 {align = 2} : (i16) -> i16
  nop : () -> ()
  %returned = alloc 4 {align = 2} : (i16) -> i16
  %watched = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  store %v, %sent : (i16, i16) -> ()
  store.i8 7, %sent : (i16, i16) -> ()
  blit %sent, %returned {size = 2} : (i16, i16) -> ()
  nop : () -> ()
  store %v, %sent : (i16, i16) -> ()
  call @take(%sent) : (i16 {byval = !pair}) -> ()
  store %v, %watched : (i16, i16) -> ()
  %w = load %watched {volatile} : (i16) -> i16
  store 0, %sent : (i16, i16) -> ()
  jump ^head

^head:
  %old = load %sent : (i16) -> i16
  %more = cmp.slt %old, %n : (i16, i16) -> i16
  brif %more, ^latch, ^done

^latch:
  %next = add %old, 1 : (i16, i16) -> i16
  store %next, %sent : (i16, i16) -> ()
  jump ^head

^done:
  store %n, %sent : (i16, i16) -> ()
  %last = load %sent : (i16) -> i16
  ret %returned
}
)");
  const auto record = record_pass(context, pepp::tc::Pass::CoalesceStackSlots, module);
  CHECK(counter_value(record, CoalesceStackSlotsCounter::StoresRemoved) == 3);
  CHECK(counter_value(record, CoalesceStackSlotsCounter::SlotsFused) == 3);
  CHECK(counter_value(record, CoalesceStackSlotsCounter::BlitsRemoved) == 0);

  Module shared;
  // Sibling blocks access %left and %right, and %left has the larger alignment. %from is dead after the blit into %to.
  // Fusing %low and %high would make the regions of the blit between them overlap.
  Function &fused = parse_function(R"(define @share(%c: i16, %v: i32) -> i16 {
^start:
  %left = alloc 2 {align = 4} : (i16) -> i16
  %right = alloc 4 {align = 2} : (i16) -> i16
  %from = alloc 4 {align = 2} : (i16) -> i16
  %to = alloc 4 {align = 2} : (i16) -> i16
  %low = alloc 4 {align = 2} : (i16) -> i16
  %high = alloc 4 {align = 2} : (i16) -> i16
  brif %c, ^left, ^right

^left:
  store %c, %left : (i16, i16) -> ()
  %l = load %left : (i16) -> i16
  jump ^join(%l)

^right:
  store %c, %right : (i16, i16) -> ()
  %r = load %right : (i16) -> i16
  jump ^join(%r)

^join(%n: i16):
  store %v, %from : (i32, i16) -> ()
  blit %from, %to {size = 4} : (i16, i16) -> ()
  %first = load %to : (i16) -> i32
  store %first, %low : (i32, i16) -> ()
  %up = add %high, 1 : (i16, i16) -> i16
  blit %low, %up {size = 2} : (i16, i16) -> ()
  %second = load %up : (i16) -> i16
  %sum = add %n, %second : (i16, i16) -> i16
  ret %sum
}
)",
                                   shared, sources);
  PassContext shared_context(sources);
  shared_context.start_pass(pepp::tc::Pass::CoalesceStackSlots);
  coalesce_stack_slots(fused, shared.layout, &shared_context);
  CHECK(verify(fused, shared).empty());
  CHECK(verify_ssa(fused, shared).empty());
  CHECK(to_string(fused, shared, sources) == R"(define @share(%c: i16, %v: i32) -> i16 {
^start:
  %right = alloc 4 {align = 4} : (i16) -> i16
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  nop : () -> ()
  %high = alloc 4 {align = 2} : (i16) -> i16
  brif %c, ^left, ^right

^left:
  store %c, %right : (i16, i16) -> ()
  %l = load %right : (i16) -> i16
  jump ^join(%l)

^right:
  store %c, %right : (i16, i16) -> ()
  %r = load %right : (i16) -> i16
  jump ^join(%r)

^join(%n: i16):
  store %v, %right : (i32, i16) -> ()
  nop : () -> ()
  %first = load %right : (i16) -> i32
  store %first, %right : (i32, i16) -> ()
  %up = add %high, 1 : (i16, i16) -> i16
  blit %right, %up {size = 2} : (i16, i16) -> ()
  %second = load %up : (i16) -> i16
  %sum = add %n, %second : (i16, i16) -> i16
  ret %sum
}
)");
  const auto shared_record = record_pass(shared_context, pepp::tc::Pass::CoalesceStackSlots, shared);
  CHECK(counter_value(shared_record, CoalesceStackSlotsCounter::SlotsFused) == 4);
  CHECK(counter_value(shared_record, CoalesceStackSlotsCounter::BlitsRemoved) == 1);

  // The loop of ^left and ^right has two entries, so target order and loop-weight order disagree on its back edge.
  // %carried is live through ^left, so %temp must not share its memory. Loops built in target order would miss that
  // part of the live range of %carried.
  constexpr std::string_view two_entry_source = R"(define @entries(%c: i16, %v: i16) -> i16 {
^start:
  %carried = alloc 2 {align = 2} : (i16) -> i16
  %temp = alloc 2 {align = 2} : (i16) -> i16
  store %v, %carried : (i16, i16) -> ()
  brif %c, ^spin, ^side

^spin:
  brif %c, ^spin, ^left

^side:
  jump ^right

^left:
  store %c, %carried : (i16, i16) -> ()
  store %v, %temp : (i16, i16) -> ()
  %t = load %temp : (i16) -> i16
  brif %t, ^right, ^exit

^right:
  %r = load %carried : (i16) -> i16
  brif %r, ^left, ^exit

^exit:
  ret %c
}
)";
  Module irreducible_module;
  Function &irreducible = parse_function(two_entry_source, irreducible_module, sources);
  coalesce_stack_slots(irreducible, irreducible_module.layout);
  CHECK(verify(irreducible, irreducible_module).empty());
  CHECK(verify_ssa(irreducible, irreducible_module).empty());
  CHECK(to_string(irreducible, irreducible_module, sources) == two_entry_source);
}
