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
#include "../run_pass.hpp"

namespace {
using namespace pepp::tc::ssa;

pepp::tc::observe::FunctionRecord rewrite(std::string_view text) {
  return run_pass(text, pepp::tc::Pass::EliminateRedundantLoads);
}
} // namespace

TEST_CASE("IL redundant load elimination in a block", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // The searches for %b and %c pass the replaced loads above and reach the store. Nothing stored the byte at @g+3, so
  // %fresh stays. %narrow stays too, since the i32 in %fresh would need a second instruction. %long stays, since the
  // stored f32 would need a bitcast before the ext. The search for %local passes the call, since %kept does not escape.
  // The search for %past passes the volatile load and finds %v.
  auto record = rewrite(R"(define @straight(%v: i16, %f: f32) {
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
  %kept = alloc 2 {align = 2} : (i16) -> i16
  store %v, %kept : (i16, i16) -> ()
  call @h() : () -> ()
  %local = load %kept : (i16) -> i16
  store %v, @g+14 : (i16, i16) -> ()
  %volatile = load @g+14 {volatile} : (i16) -> i16
  %past = load @g+14 : (i16) -> i16
  ret
}
)");
  CHECK(*record.text == R"(define @straight(%v: i16, %f: f32) {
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
  %kept = alloc 2 {align = 2} : (i16) -> i16
  store %v, %kept : (i16, i16) -> ()
  call @h() : () -> ()
  %local = copy %v : (i16) -> i16
  store %v, @g+14 : (i16, i16) -> ()
  %volatile = load @g+14 {volatile} : (i16) -> i16
  %past = copy %v : (i16) -> i16
  ret
}
)");

  // Every load stays. A call, a vastart, a store through %q and a store to undef each end the search for a global's
  // stored value. %part and %shifted overlap the stored bytes without covering them exactly. A volatile store supplies
  // no value, %nowhere has no location, and the unreachable ^dead stops the search for %orphan.
  constexpr std::string_view stops = R"(define @stops(%v: i16, %q: i16) {
^start:
  store %v, @g+4 : (i16, i16) -> ()
  call @h() : () -> ()
  %global = load @g+4 : (i16) -> i16
  store %v, @g+4 : (i16, i16) -> ()
  vastart %q : (i16) -> ()
  %started = load @g+4 : (i16) -> i16
  store %v, @g+6 : (i16, i16) -> ()
  store %v, %q : (i16, i16) -> ()
  %aliased = load @g+6 : (i16) -> i16
  store %v, @g+8 : (i16, i16) -> ()
  %part = load.u8 @g+8 : (i16) -> i16
  %shifted = load @g+9 : (i16) -> i16
  store %v, @g+14 {volatile} : (i16, i16) -> ()
  %stored = load @g+14 : (i16) -> i16
  store %v, @g+16 : (i16, i16) -> ()
  %nowhere = load undef : (i16) -> i16
  store 1, undef : (i16, i16) -> ()
  %lost = load @g+16 : (i16) -> i16
  store %v, @g+18 : (i16, i16) -> ()
  jump ^join

^dead:
  store %v, @g+18 : (i16, i16) -> ()
  jump ^join

^join:
  %orphan = load @g+18 : (i16) -> i16
  ret
}
)";
  CHECK(*rewrite(stops).text == stops);

  // The stores to @g and through %q cannot write @hidden, internal data whose address never escapes. The call may
  // write it.
  auto internal = rewrite(R"(@hidden = internal global <{i16 0}>
define @statics(%v: i16, %q: i16) {
^start:
  store %v, @hidden : (i16, i16) -> ()
  store 1, @g : (i16, i16) -> ()
  store 2, %q : (i16, i16) -> ()
  %a = load @hidden : (i16) -> i16
  call @h() : () -> ()
  %b = load @hidden : (i16) -> i16
  ret
}
)");
  CHECK(*internal.text == R"(define @statics(%v: i16, %q: i16) {
^start:
  store %v, @hidden : (i16, i16) -> ()
  store 1, @g : (i16, i16) -> ()
  store 2, %q : (i16, i16) -> ()
  %a = copy %v : (i16) -> i16
  call @h() : () -> ()
  %b = load @hidden : (i16) -> i16
  ret
}
)");
}

TEST_CASE("IL redundant load elimination at joins", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // ^join gets parameters for @g and @g+2, with arguments on all three incoming edges. %x and %y share the first
  // parameter. %x.byte copies the second parameter, since a load.s8 produced each argument. %partial and %mixed stay,
  // since ^b supplies no value for %partial, and a parameter for %mixed would need two classes.
  auto record = rewrite(R"(define @merge(%c: i16, %v: i16, %w: i16, %f: f32, %n: i32) {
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
)");
  CHECK(*record.text == R"(define @merge(%c: i16, %v: i16, %w: i16, %f: f32, %n: i32) {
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
  CHECK(counter_value(record, RedundantLoadsCounter::BlockParamsInserted) == 2);

  // The search for %after passes the replaced %again and finds %first on both paths, so %after needs no parameter.
  record = rewrite(R"(define @rejoin(%c: i16) {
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
)");
  CHECK(*record.text == R"(define @rejoin(%c: i16) {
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
}

TEST_CASE("IL redundant load elimination in loops", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // The pass moves %n and %m out of the loop and computes the address of %m again before the loop. %again reuses the
  // load inserted for %n. The search for %x goes around the back edge and past %y to the store, so neither %x nor %y
  // needs a parameter. %deref stays, since the loop defines %pointer, its address.
  auto record = rewrite(R"(define @bound(%q: i16, %v: i16) {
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
  %pointer = load @p {volatile} : (i16) -> i16
  %deref = load %pointer : (i16) -> i16
  %next = add %i, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  ret
}
)");
  CHECK(*record.text == R"(define @bound(%q: i16, %v: i16) {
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
  %pointer = load @p {volatile} : (i16) -> i16
  %deref = load %pointer : (i16) -> i16
  %next = add %i, 1 : (i16, i16) -> i16
  %more = cmp.slt %next, %n : (i16, i16) -> i16
  brif %more, ^loop(%next), ^exit

^exit:
  ret
}
)");

  // The back edge passes the stored value, and a load inserted before the loop supplies the entry value. That load is a
  // load.s8 like %x, since the i16 holding %next is wider than the stored byte.
  record = rewrite(R"(define @stored(%n: i16) {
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
)");
  CHECK(*record.text == R"(define @stored(%n: i16) {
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

  // The pass moves %x out of both loops. The load inserted between the loops becomes a copy of the outermost one.
  record = rewrite(R"(define @nested(%n: i16) {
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
)");
  CHECK(*record.text == R"(define @nested(%n: i16) {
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

  // %header stays, since the loop's store to @g+3 overwrites one of its two bytes.
  constexpr std::string_view overwritten = R"(define @overwritten(%c: i16) {
^start:
  jump ^loop

^loop:
  %header = load @g+2 : (i16) -> i16
  store.i8 %c, @g+3 : (i16, i16) -> ()
  brif %c, ^loop, ^exit

^exit:
  ret
}
)";
  CHECK(*rewrite(overwritten).text == overwritten);
}

TEST_CASE("IL redundant load elimination across blits", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // %field copies %v through the first two blits. The search for the bytes at %b.field starts above the second blit, so
  // it never meets the later store, and goes up into ^start. The last blit writes only one of the two bytes at
  // %c.field, so %part stays.
  auto record = rewrite(R"(define @copied(%v: i16) {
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
)");
  CHECK(*record.text == R"(define @copied(%v: i16) {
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

  // %x stays. Past the blit, the search adds no block parameter, so it fails at ^join.
  constexpr std::string_view joined = R"(define @joined(%c: i16, %v: i16) {
^start:
  %a = alloc 2 {align = 2} : (i16) -> i16
  %b = alloc 2 {align = 2} : (i16) -> i16
  store %v, %a : (i16, i16) -> ()
  brif %c, ^then, ^join

^then:
  jump ^join

^join:
  blit %a, %b {size = 2} : (i16, i16) -> ()
  %x = load %b : (i16) -> i16
  ret
}
)";
  CHECK(*rewrite(joined).text == joined);
}
