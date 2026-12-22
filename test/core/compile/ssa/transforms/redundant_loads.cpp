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

#include "core/compile/ir_ssa/transforms/redundant_loads.hpp"
#include <catch/catch.hpp>
#include <string_view>
#include "../parse_function.hpp"
#include "../record_pass.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/langs/ssa/printer.hpp"

TEST_CASE("IL redundant load elimination", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // Runs eliminate_redundant_loads() on a function, copies the pass counters into a FunctionRecord, and returns the
  // function's text.
  const auto rewrite = [](std::string_view text, pepp::tc::observe::FunctionRecord &record) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(text, module, sources);
    PassContext context(sources);
    context.start_pass(pepp::tc::Pass::EliminateRedundantLoads);
    eliminate_redundant_loads(fn, module.layout, &context);
    CHECK(verify(fn, module).empty());
    CHECK(verify_ssa(fn, module).empty());
    record = record_pass(context, pepp::tc::Pass::EliminateRedundantLoads, module);
    return to_string(fn, module, sources);
  };
  pepp::tc::observe::FunctionRecord record;

  // %b and %c pass the replaced loads above them and reach the store. Nothing stored the byte at @g+3, so %fresh stays.
  // %narrow stays too, since the i32 in %fresh would need a second instruction. %long stays, since the stored f32 would
  // need a bitcast before the ext.
  CHECK(rewrite(R"(define @straight(%v: i16, %f: f32) {
^start:
  store %v, @g : (i16, i16) -> ()
  %a = load @g : (i16) -> i16
  %b = load @g : (i16) -> i16
  %c = load @g : (i16) -> i16
  store.i8 %v, @g+2 : (i16, i16) -> ()
  %s = load.s8 @g+2 : (i16) -> i16
  %u = load.u8 @g+2 : (i16) -> i16
  %s.wide = load.s8 @g+2 : (i16) -> i32
  %fresh = load.s8 @g+3 : (i16) -> i32
  %narrow = load.s8 @g+3 : (i16) -> i16
  %again = load.s8 @g+3 : (i16) -> i16
  %wide = load.s8 @g+3 : (i16) -> i32
  store %f, @g+4 : (f32, i16) -> ()
  %same = load @g+4 : (i16) -> f32
  %bits = load @g+4 : (i16) -> i32
  %long = load.s32 @g+4 : (i16) -> i64
  store 7, @g+8 : (i32, i16) -> ()
  %seven = load @g+8 : (i16) -> f32
  store.i8 -1, @g+12 : (i16, i16) -> ()
  %byte = load.u8 @g+12 : (i16) -> i16
  ret
}
)",
                record) == R"(define @straight(%v: i16, %f: f32) {
^start:
  store %v, @g : (i16, i16) -> ()
  %a = copy %v : (i16) -> i16
  %b = copy %v : (i16) -> i16
  %c = copy %v : (i16) -> i16
  store.i8 %v, @g+2 : (i16, i16) -> ()
  %s = ext.s8 %v : (i16) -> i16
  %u = ext.u8 %v : (i16) -> i16
  %s.wide = ext.s8 %v : (i16) -> i32
  %fresh = load.s8 @g+3 : (i16) -> i32
  %narrow = load.s8 @g+3 : (i16) -> i16
  %again = copy %narrow : (i16) -> i16
  %wide = ext.s8 %narrow : (i16) -> i32
  store %f, @g+4 : (f32, i16) -> ()
  %same = copy %f : (f32) -> f32
  %bits = bitcast %f : (f32) -> i32
  %long = load.s32 @g+4 : (i16) -> i64
  store 7, @g+8 : (i32, i16) -> ()
  %seven = bitcast 7 : (i32) -> f32
  store.i8 -1, @g+12 : (i16, i16) -> ()
  %byte = ext.u8 -1 : (i16) -> i16
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 12);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 0);

  // Only %blitted, %local, %still and %past change. %volatile and %nowhere are never candidates. Each other load lacks
  // a value on some path, or a write may reach its location first.
  CHECK(rewrite(R"(define @stops(%v: i16, %q: i16) {
^start:
  %unset = load @g : (i16) -> i16
  %kept = alloc 2 {align = 2} : (i16) -> i16
  %leaked = alloc 2 {align = 2} : (i16) -> i16
  %copied = alloc 2 {align = 2} : (i16) -> i16
  store %v, %kept : (i16, i16) -> ()
  store %v, %leaked : (i16, i16) -> ()
  store %leaked, @g+2 : (i16, i16) -> ()
  blit %kept, %copied {size = 2} : (i16, i16) -> ()
  %blitted = load %copied : (i16) -> i16
  store %v, @g+4 : (i16, i16) -> ()
  call @h() : () -> ()
  %global = load @g+4 : (i16) -> i16
  %escaped = load %leaked : (i16) -> i16
  %local = load %kept : (i16) -> i16
  store %v, @g+4 : (i16, i16) -> ()
  vastart %q : (i16) -> ()
  %started = load @g+4 : (i16) -> i16
  store %v, @g+6 : (i16, i16) -> ()
  store %v, %q : (i16, i16) -> ()
  %aliased = load @g+6 : (i16) -> i16
  %still = load %kept : (i16) -> i16
  store %v, @g+8 : (i16, i16) -> ()
  %part = load.u8 @g+9 : (i16) -> i16
  %pointer = load @g+10 : (i16) -> i16
  %deref = load %pointer : (i16) -> i16
  store %v, @g+12 : (i16, i16) -> ()
  %volatile = load @g+12 {volatile} : (i16) -> i16
  %past = load @g+12 : (i16) -> i16
  store %v, @g+14 {volatile} : (i16, i16) -> ()
  %stored = load @g+14 : (i16) -> i16
  store %v, @g+16 : (i16, i16) -> ()
  %nowhere = load undef : (i16) -> i16
  store 1, undef : (i16, i16) -> ()
  %lost = load @g+16 : (i16) -> i16
  store %v, @g+18 : (i16, i16) -> ()
  jump ^join

^dead:
  jump ^join

^join:
  %orphan = load @g+18 : (i16) -> i16
  ret
}
)",
                record) == R"(define @stops(%v: i16, %q: i16) {
^start:
  %unset = load @g : (i16) -> i16
  %kept = alloc 2 {align = 2} : (i16) -> i16
  %leaked = alloc 2 {align = 2} : (i16) -> i16
  %copied = alloc 2 {align = 2} : (i16) -> i16
  store %v, %kept : (i16, i16) -> ()
  store %v, %leaked : (i16, i16) -> ()
  store %leaked, @g+2 : (i16, i16) -> ()
  blit %kept, %copied {size = 2} : (i16, i16) -> ()
  %blitted = copy %v : (i16) -> i16
  store %v, @g+4 : (i16, i16) -> ()
  call @h() : () -> ()
  %global = load @g+4 : (i16) -> i16
  %escaped = load %leaked : (i16) -> i16
  %local = copy %v : (i16) -> i16
  store %v, @g+4 : (i16, i16) -> ()
  vastart %q : (i16) -> ()
  %started = load @g+4 : (i16) -> i16
  store %v, @g+6 : (i16, i16) -> ()
  store %v, %q : (i16, i16) -> ()
  %aliased = load @g+6 : (i16) -> i16
  %still = copy %v : (i16) -> i16
  store %v, @g+8 : (i16, i16) -> ()
  %part = load.u8 @g+9 : (i16) -> i16
  %pointer = load @g+10 : (i16) -> i16
  %deref = load %pointer : (i16) -> i16
  store %v, @g+12 : (i16, i16) -> ()
  %volatile = load @g+12 {volatile} : (i16) -> i16
  %past = copy %v : (i16) -> i16
  store %v, @g+14 {volatile} : (i16, i16) -> ()
  %stored = load @g+14 : (i16) -> i16
  store %v, @g+16 : (i16, i16) -> ()
  %nowhere = load undef : (i16) -> i16
  store 1, undef : (i16, i16) -> ()
  %lost = load @g+16 : (i16) -> i16
  store %v, @g+18 : (i16, i16) -> ()
  jump ^join

^dead:
  jump ^join

^join:
  %orphan = load @g+18 : (i16) -> i16
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 4);

  // ^join gets parameters for @g and @g+2, with arguments on all three incoming edges. %x and %y share the first
  // parameter. %x.byte copies the second parameter, since a load.s8 produced each argument. %partial has no value
  // through ^b, and %mixed would need two classes.
  CHECK(rewrite(R"(define @merge(%c: i16, %v: i16, %w: i16, %f: f32, %n: i32) {
^start:
  store %v, @g : (i16, i16) -> ()
  brif %c, ^a, ^b

^a:
  store %w, @g : (i16, i16) -> ()
  %a.byte = load.s8 @g+2 : (i16) -> i16
  store %f, @g+4 : (f32, i16) -> ()
  store %w, @g+8 : (i16, i16) -> ()
  brif %c, ^join(1), ^join(2)

^b:
  %b.byte = load.s8 @g+2 : (i16) -> i16
  store %n, @g+4 : (i32, i16) -> ()
  jump ^join(3)

^join(%k: i16):
  brif %c, ^k, ^l

^k:
  %x = load @g : (i16) -> i16
  %x.byte = load.s8 @g+2 : (i16) -> i16
  jump ^end(%x)

^l:
  %y = load @g : (i16) -> i16
  %partial = load @g+8 : (i16) -> i16
  %mixed = load @g+4 : (i16) -> f32
  jump ^end(%y)

^end(%r: i16):
  ret
}
)",
                record) == R"(define @merge(%c: i16, %v: i16, %w: i16, %f: f32, %n: i32) {
^start:
  store %v, @g : (i16, i16) -> ()
  brif %c, ^a, ^b

^a:
  store %w, @g : (i16, i16) -> ()
  %a.byte = load.s8 @g+2 : (i16) -> i16
  store %f, @g+4 : (f32, i16) -> ()
  store %w, @g+8 : (i16, i16) -> ()
  brif %c, ^join(1, %w, %a.byte), ^join(2, %w, %a.byte)

^b:
  %b.byte = load.s8 @g+2 : (i16) -> i16
  store %n, @g+4 : (i32, i16) -> ()
  jump ^join(3, %v, %b.byte)

^join(%k: i16, %0: i16, %1: i16):
  brif %c, ^k, ^l

^k:
  %x = copy %0 : (i16) -> i16
  %x.byte = copy %1 : (i16) -> i16
  jump ^end(%x)

^l:
  %y = copy %0 : (i16) -> i16
  %partial = load @g+8 : (i16) -> i16
  %mixed = load @g+4 : (i16) -> f32
  jump ^end(%y)

^end(%r: i16):
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 3);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 2);

  // %after passes the replaced %again, so it finds %first on both paths and needs no parameter.
  CHECK(rewrite(R"(define @rejoin(%c: i16) {
^start:
  %first = load @g : (i16) -> i16
  brif %c, ^then, ^join

^then:
  %again = load @g : (i16) -> i16
  jump ^join

^join:
  %after = load @g : (i16) -> i16
  ret
}
)",
                record) == R"(define @rejoin(%c: i16) {
^start:
  %first = load @g : (i16) -> i16
  brif %c, ^then, ^join

^then:
  %again = copy %first : (i16) -> i16
  jump ^join

^join:
  %after = copy %first : (i16) -> i16
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 2);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 0);

  // Nothing in the loop writes @g, so %x needs no parameter. The store of %next reaches %i around the back edge.
  CHECK(rewrite(R"(define @loop(%v: i16, %n: i16) -> i16 {
^start:
  store %v, @g : (i16, i16) -> ()
  store 0, @g+2 : (i16, i16) -> ()
  jump ^loop

^loop:
  %x = load @g : (i16) -> i16
  %i = load @g+2 : (i16) -> i16
  %next = add %i, %x : (i16, i16) -> i16
  store %next, @g+2 : (i16, i16) -> ()
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop, ^exit

^exit:
  %last = load @g+2 : (i16) -> i16
  ret %last
}
)",
                record) == R"(define @loop(%v: i16, %n: i16) -> i16 {
^start:
  store %v, @g : (i16, i16) -> ()
  store 0, @g+2 : (i16, i16) -> ()
  jump ^loop(0)

^loop(%0: i16):
  %x = copy %v : (i16) -> i16
  %i = copy %0 : (i16) -> i16
  %next = add %i, %x : (i16, i16) -> i16
  store %next, @g+2 : (i16, i16) -> ()
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  %last = copy %next : (i16) -> i16
  ret %last
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 3);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 1);

  // %n and %m move out of the loop, and the pass computes the address of %m again before the loop. %again reuses the
  // load inserted for %n. The search for %x goes around the back edge and past %y to the store, so neither %x nor %y
  // needs a parameter.
  CHECK(rewrite(R"(define @bound(%q: i16, %v: i16) {
^start:
  store %v, @h : (i16, i16) -> ()
  jump ^loop(0)

^loop(%i: i16):
  %n = load @g : (i16) -> i16
  %field = add %q, 2 : (i16, i16) -> i16
  %m = load %field : (i16) -> i16
  %again = load @g : (i16) -> i16
  %x = load @h : (i16) -> i16
  %y = load @h : (i16) -> i16
  %next = add %i, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  ret
}
)",
                record) == R"(define @bound(%q: i16, %v: i16) {
^start:
  store %v, @h : (i16, i16) -> ()
  %0 = load @g : (i16) -> i16
  %1 = add %q, 2 : (i16, i16) -> i16
  %2 = load %1 : (i16) -> i16
  jump ^loop(0)

^loop(%i: i16):
  %n = copy %0 : (i16) -> i16
  %field = add %q, 2 : (i16, i16) -> i16
  %m = copy %2 : (i16) -> i16
  %again = copy %0 : (i16) -> i16
  %x = copy %v : (i16) -> i16
  %y = copy %v : (i16) -> i16
  %next = add %i, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 5);
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsInserted) == 2);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 0);

  // The back edge holds the stored value, and a load inserted before the loop holds the value on entry. The inserted
  // load is a load.s8 like %x, since the i16 holding %next is wider than the stored byte.
  CHECK(rewrite(R"(define @stored(%n: i16) {
^start:
  jump ^loop

^loop:
  %x = load.s8 @b : (i16) -> i16
  %next = add %x, 1 : (i16, i16) -> i16
  store.i8 %next, @b : (i16, i16) -> ()
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop, ^exit

^exit:
  ret
}
)",
                record) == R"(define @stored(%n: i16) {
^start:
  %0 = load.s8 @b : (i16) -> i16
  jump ^loop(%0)

^loop(%1: i16):
  %x = ext.s8 %1 : (i16) -> i16
  %next = add %x, 1 : (i16, i16) -> i16
  store.i8 %next, @b : (i16, i16) -> ()
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsInserted) == 1);
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 1);

  // The load of %x moves out of both loops. The load inserted between the loops becomes a copy of the load inserted
  // before them.
  CHECK(rewrite(R"(define @nested(%n: i16) {
^start:
  jump ^outer(0)

^outer(%i: i16):
  jump ^inner(0)

^inner(%j: i16):
  %x = load.s8 @g : (i16) -> i32
  %jn = add %j, 1 : (i16, i16) -> i16
  %less = cmp.slt %jn, %n : (i16, i16) -> i16
  brif %less, ^inner(%jn), ^latch

^latch:
  %in = add %i, 1 : (i16, i16) -> i16
  %again = cmp.slt %in, %n : (i16, i16) -> i16
  brif %again, ^outer(%in), ^exit

^exit:
  ret
}
)",
                record) == R"(define @nested(%n: i16) {
^start:
  %0 = load.s8 @g : (i16) -> i32
  jump ^outer(0)

^outer(%i: i16):
  %1 = copy %0 : (i32) -> i32
  jump ^inner(0)

^inner(%j: i16):
  %x = copy %1 : (i32) -> i32
  %jn = add %j, 1 : (i16, i16) -> i16
  %less = cmp.slt %jn, %n : (i16, i16) -> i16
  brif %less, ^inner(%jn), ^latch

^latch:
  %in = add %i, 1 : (i16, i16) -> i16
  %again = cmp.slt %in, %n : (i16, i16) -> i16
  brif %again, ^outer(%in), ^exit

^exit:
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 2);
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsInserted) == 2);

  // %header stays, since the loop's store to @g+3 overwrites half of the location which %header reads. %behind stays,
  // since an iteration may skip it.
  constexpr std::string_view guarded = R"(define @guarded(%c: i16) {
^start:
  jump ^loop

^loop:
  %header = load @g+2 : (i16) -> i16
  store.i8 %c, @g+3 : (i16, i16) -> ()
  brif %c, ^then, ^latch

^then:
  %behind = load @g : (i16) -> i16
  jump ^latch

^latch:
  brif %c, ^loop, ^exit

^exit:
  ret
}
)";
  CHECK(rewrite(guarded, record) == guarded);
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 0);
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsInserted) == 0);

  // %field copies %v through both blits. The search for the bytes at %b.field starts above the second blit, so it never
  // meets the later store, and goes up into ^start. The last blit writes only one of the two bytes at %c.field, so
  // %part stays.
  CHECK(rewrite(R"(define @copied(%v: i16) {
^start:
  %a = alloc 4 {align = 2} : (i16) -> i16
  %b = alloc 4 {align = 2} : (i16) -> i16
  %c = alloc 4 {align = 2} : (i16) -> i16
  %a.field = add %a, 2 : (i16, i16) -> i16
  %b.field = add %b, 2 : (i16, i16) -> i16
  %c.field = add %c, 2 : (i16, i16) -> i16
  store %v, %a.field : (i16, i16) -> ()
  blit %a, %b {size = 4} : (i16, i16) -> ()
  jump ^next

^next:
  blit %b, %c {size = 4} : (i16, i16) -> ()
  store 1, %b.field : (i16, i16) -> ()
  %field = load %c.field : (i16) -> i16
  blit %a, %c {size = 3} : (i16, i16) -> ()
  %part = load %c.field : (i16) -> i16
  ret
}
)",
                record) == R"(define @copied(%v: i16) {
^start:
  %a = alloc 4 {align = 2} : (i16) -> i16
  %b = alloc 4 {align = 2} : (i16) -> i16
  %c = alloc 4 {align = 2} : (i16) -> i16
  %a.field = add %a, 2 : (i16, i16) -> i16
  %b.field = add %b, 2 : (i16, i16) -> i16
  %c.field = add %c, 2 : (i16, i16) -> i16
  store %v, %a.field : (i16, i16) -> ()
  blit %a, %b {size = 4} : (i16, i16) -> ()
  jump ^next

^next:
  blit %b, %c {size = 4} : (i16, i16) -> ()
  store 1, %b.field : (i16, i16) -> ()
  %field = copy %v : (i16) -> i16
  blit %a, %c {size = 3} : (i16, i16) -> ()
  %part = load %c.field : (i16) -> i16
  ret
}
)");
  CHECK(counter_value(record, RedundantLoadsCounter::LoadsReplaced) == 1);
}
