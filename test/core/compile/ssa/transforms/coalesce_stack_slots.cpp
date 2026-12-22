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
  // second store's value. On the next iteration, ^head reads the value stored to %carried by ^latch.
  Function &fn = parse_function(R"(!pair = { i16, i16 }
define @locals(%v: i16, %n: i16) -> !pair {
^start:
  %unread = alloc 2 {align = 2} : (i16) -> i16
  %twice = alloc 2 {align = 2} : (i16) -> i16
  %sent = alloc 4 {align = 2} : (i16) -> i16
  %returned = alloc 4 {align = 2} : (i16) -> i16
  %watched = alloc 2 {align = 2} : (i16) -> i16
  %carried = alloc 2 {align = 2} : (i16) -> i16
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
  %twice = alloc 2 {align = 2} : (i16) -> i16
  %sent = alloc 4 {align = 2} : (i16) -> i16
  %returned = alloc 4 {align = 2} : (i16) -> i16
  %watched = alloc 2 {align = 2} : (i16) -> i16
  %carried = alloc 2 {align = 2} : (i16) -> i16
  nop : () -> ()
  nop : () -> ()
  store %v, %twice : (i16, i16) -> ()
  store.i8 7, %twice : (i16, i16) -> ()
  blit %twice, %returned {size = 2} : (i16, i16) -> ()
  nop : () -> ()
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
  ret %returned
}
)");
  const auto record = record_pass(context, pepp::tc::Pass::CoalesceStackSlots, module);
  CHECK(counter_value(record, CoalesceStackSlotsCounter::StoresRemoved) == 3);
}
