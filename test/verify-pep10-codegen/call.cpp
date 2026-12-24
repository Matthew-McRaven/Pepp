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

#include <catch/catch.hpp>
#include <string_view>
#include "../core/compile/backend/pep10/frame_of.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 call selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep with %a and %b swapped, moving each into the other's register or slot. The callee
  // stores through the slot address passed last. A second call discards its result, so only its store matters. The
  // terms of %h have distinct weights, so swapped arguments change the result.
  constexpr std::string_view il = R"(@g = global <{ i16 0 }>
define @f(%a: i16, %b: i16, %n: i16, %p: i16) -> i16 {
^start:
  %x = alloc 2 {align = 2} : (i16) -> i16
  %y = alloc 2 {align = 2} : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  store %b, %p : (i16, i16) -> ()
  ret %a

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %b : (i16, i16) -> i16
  %l = sub %a, %b : (i16, i16) -> i16
  %r = call @f(%b, %a, %m, %x) : (i16, i16, i16, i16) -> i16
  call @f(undef, 1000, 0, %y) : (i16, i16, i16, i16) -> i16
  store %l, %p : (i16, i16) -> ()
  %s = load %x : (i16) -> i16
  %t = load %y : (i16) -> i16
  %h1 = add %r, %r : (i16, i16) -> i16
  %h = add %h1, %r : (i16, i16) -> i16
  %h = add %h, %s : (i16, i16) -> i16
  %h2 = add %h, %h : (i16, i16) -> i16
  %h = add %h2, %h : (i16, i16) -> i16
  %h = add %h, %t : (i16, i16) -> i16
  %h3 = add %h, %h : (i16, i16) -> i16
  %h = add %h3, %h : (i16, i16) -> i16
  %h = add %h, %a : (i16, i16) -> i16
  %h4 = add %h, %h : (i16, i16) -> i16
  %h = add %h4, %h : (i16, i16) -> i16
  %h = add %h, %k : (i16, i16) -> i16
  ret %h
}
define @main() -> i16 {
^start:
  %r = call @f(-16657, 23161, 3, @g) : (i16, i16, i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   6,i
         LDWA    0x5A79,i
         STWA    0,s
         LDWA    3,i
         STWA    2,s
         LDWA    g,i
         STWA    4,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   6,i
         RET
)";
  check_random_assignments(il, caller);

  // A call with one constant argument and a read result selects LDWA, CALL and STWA. A call with neither selects only
  // CALL.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%n: i16) -> i16 {
^start:
  %r = call @f(7) : (i16) -> i16
  call @f() : () -> i16
  ret %r
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 0}, assignment.registers) == 9);
  CHECK(selector.size_in_bytes({fn.start(), 0}, assignment.registers) == 9);
  CHECK(selector.size_in_bytes({fn.start(), 1}, assignment.registers) == 3);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 extends a narrow undef", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // The first call of @g leaves stale bits in A and in its stack argument, and @g would add them if the second call
  // passed nothing. @f returns undef while A holds the sum, so an unplaced result would make @main add the sum twice.
  constexpr std::string_view il = R"(@sum = global <{ i16 0 }>
define @f() -> u8 {
^start:
  %x = call @g(-100, 200) : (s8, u8) -> i16
  %y = call @g(undef, undef) : (s8, u8) -> i16
  %s = add %x, %y : (i16, i16) -> i16
  store %s, @sum : (i16, i16) -> ()
  ret undef
}
define @g(%a: s8, %b: u8) -> i16 {
^start:
  %t = add %a, %b : (i16, i16) -> i16
  ret %t
}
define @main() -> i16 {
^start:
  %r = call @f() : () -> u8
  %o = load @sum : (i16) -> i16
  %t = add %r, %o : (i16, i16) -> i16
  ret %t
}
)";
  constexpr std::string_view caller = R"(main:    CALL    f
         ADDA    sum,d
         RET
g:       ADDA    2,s
         RET
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 indirect call selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls @g and @h through pointers loaded from a table, @r through the parameter %p, and @k through a pointer with
  // an unknown base. @h returns 2 * %a + %b, so passing %h as %a and subtracting %h twice from the result leaves %v2,
  // which holds no address. The call of %k passes nothing, so it reserves only the scratch word. @f discards the second
  // result of %p, whose memory lies below the scratch word. Each term of %s has a different weight.
  constexpr std::string_view il = R"(!pair = { i16, i16 }
@table = constant <{ i16 @g, i16 @h }>
define @f(%x: i16, %p: i16) -> i16 {
^start:
  %g = load @table : (i16) -> i16
  %second = add @table, 2 : (i16, i16) -> i16
  %h = load %second : (i16) -> i16
  %zero = sub %x, %x : (i16, i16) -> i16
  %k = add @k, %zero : (i16, i16) -> i16
  %m = add %x, 5 : (i16, i16) -> i16
  %v1 = call %g(%x, %m) : (i16, i16) -> i16
  %v2 = call %g(%x, %v1) : (i16, i16) -> i16
  %v3 = call %h(%h, %v2) : (i16, i16) -> i16
  %v4 = call %k() : () -> i16
  %r = call %p(%v4) : (i16) -> !pair
  call %p(%m) : (i16) -> !pair
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %d = sub %v3, %h : (i16, i16) -> i16
  %d = sub %d, %h : (i16, i16) -> i16
  %t1 = add %v1, %v1 : (i16, i16) -> i16
  %s = add %t1, %v1 : (i16, i16) -> i16
  %s = add %s, %v2 : (i16, i16) -> i16
  %t2 = add %s, %s : (i16, i16) -> i16
  %s = add %t2, %s : (i16, i16) -> i16
  %s = add %s, %d : (i16, i16) -> i16
  %t3 = add %s, %s : (i16, i16) -> i16
  %s = add %t3, %s : (i16, i16) -> i16
  %s = add %s, %r0 : (i16, i16) -> i16
  %t4 = add %s, %s : (i16, i16) -> i16
  %s = add %t4, %s : (i16, i16) -> i16
  %s = add %s, %r2 : (i16, i16) -> i16
  %t5 = add %s, %s : (i16, i16) -> i16
  %s = add %t5, %s : (i16, i16) -> i16
  %s = add %s, %m : (i16, i16) -> i16
  ret %s
}
define @g(%a: i16, %b: i16) -> i16 {
^start:
  %d = sub %a, %b : (i16, i16) -> i16
  ret %d
}
define @h(%a: i16, %b: i16) -> i16 {
^start:
  %t = add %a, %a : (i16, i16) -> i16
  %u = add %t, %b : (i16, i16) -> i16
  ret %u
}
define @k() -> i16 {
^start:
  ret 1000
}
define @r(%a: i16) -> !pair {
^start:
  %out = alloc 4 {align = 2} : (i16) -> i16
  store %a, %out : (i16, i16) -> ()
  %o2 = add %out, 2 : (i16, i16) -> i16
  store 7, %o2 : (i16, i16) -> ()
  ret %out
}
define @main() -> i16 {
^start:
  %v = call @f(300, @r) : (i16, i16) -> i16
  ret %v
}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   2,i
         LDWA    r,i
         STWA    0,s
         LDWA    300,i
         CALL    f
         ADDSP   2,i
         RET
g:       SUBA    2,s
         RET
h:       ASLA
         ADDA    2,s
         RET
k:       LDWA    1000,i
         RET
r:       STWA    2,sf
         LDWX    2,i
         LDWA    7,i
         STWA    2,sfx
         RET
)";
  check_random_assignments(il, caller);
}
