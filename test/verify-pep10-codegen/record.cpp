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

TEST_CASE("Pep/10 record copy selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f fills %out with %a's low byte, copies parts of %s and @g into it with at least one byte between any two, and
  // hashes %out. The bytes of %s are 1 through 10. A pointer computed from %zero has an unknown base. %k1 and %k2 stay
  // live across the copies. The last copy puts all of %s in the hash, so an earlier copy that changes %s changes the
  // result.
  constexpr std::string_view il = R"(@g = global <{ i16 0, i16 0, i16 0, i16 0, i16 0 }>
define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = alloc 10 {align = 2} : (i16) -> i16
  %out = alloc 56 {align = 2} : (i16) -> i16
  %end = add %out, 56 : (i16, i16) -> i16
  %p = copy %out : (i16) -> i16
  jump ^clear

^clear:
  store.i8 %a, %p : (i16, i16) -> ()
  %p = add %p, 1 : (i16, i16) -> i16
  brif cmp.ult %p, %end : (i16, i16), ^clear, ^copy

^copy:
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store 1286, %s4 : (i16, i16) -> ()
  %s6 = add %s, 6 : (i16, i16) -> i16
  store 1800, %s6 : (i16, i16) -> ()
  %s8 = add %s, 8 : (i16, i16) -> i16
  store 2314, %s8 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %ps = add %s, %zero : (i16, i16) -> i16
  %pg = add @g, %zero : (i16, i16) -> i16
  %k1 = add %a, %b : (i16, i16) -> i16
  %k2 = xor %a, %b : (i16, i16) -> i16
  blit %ps, %ps {size = 9} : (i16, i16) -> ()
  blit %s, @g {size = 10} : (i16, i16) -> ()
  %s5 = add %s, 5 : (i16, i16) -> i16
  blit %s5, @g+2 {size = 3} : (i16, i16) -> ()
  %o1 = add %out, 1 : (i16, i16) -> i16
  blit %s, %o1 {size = 1} : (i16, i16) -> ()
  %o3 = add %out, 3 : (i16, i16) -> i16
  blit @g+1, %o3 {size = 3} : (i16, i16) -> ()
  %o7 = add %out, 7 : (i16, i16) -> i16
  blit %s, %o7 {size = 4} : (i16, i16) -> ()
  %o12 = add %out, 12 : (i16, i16) -> i16
  %q12 = add %o12, %zero : (i16, i16) -> i16
  blit %s, %q12 {size = 2} : (i16, i16) -> ()
  %o15 = add %out, 15 : (i16, i16) -> i16
  blit %pg, %o15 {size = 3} : (i16, i16) -> ()
  %o19 = add %out, 19 : (i16, i16) -> i16
  %q19 = add %o19, %zero : (i16, i16) -> i16
  blit %ps, %q19 {size = 6} : (i16, i16) -> ()
  %o26 = add %out, 26 : (i16, i16) -> i16
  %q26 = add %o26, %zero : (i16, i16) -> i16
  blit %pg, %q26 {size = 9} : (i16, i16) -> ()
  %o36 = add %out, 36 : (i16, i16) -> i16
  blit @g+4, %o36 {size = 6} : (i16, i16) -> ()
  %o54 = add %out, 54 : (i16, i16) -> i16
  %q54 = add %o54, %zero : (i16, i16) -> i16
  blit %ps, %q54 {size = 1} : (i16, i16) -> ()
  %o43 = add %out, 43 : (i16, i16) -> i16
  blit %s, %o43 {size = 10} : (i16, i16) -> ()
  %h = copy 0 : (i16) -> i16
  %r = copy %out : (i16) -> i16
  jump ^hash

^hash:
  %c = load.u8 %r : (i16) -> i16
  %h1 = add %h, %h : (i16, i16) -> i16
  %h2 = add %h1, %h : (i16, i16) -> i16
  %h = add %h2, %c : (i16, i16) -> i16
  %r = add %r, 1 : (i16, i16) -> i16
  brif cmp.ult %r, %end : (i16, i16), ^hash, ^done

^done:
  %t = add %h, %k1 : (i16, i16) -> i16
  %u = add %t, %k2 : (i16, i16) -> i16
  ret %u
}
define @main() -> i16 {
^start:
  %r = call @f(-16657, 23161) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0x5A79,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);

  // With A and X free, the loop selects LDWX, LDWA, STWA, SUBX and BRC.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f() -> i16 {
^start:
  %x = alloc 6 {align = 2} : (i16) -> i16
  %y = alloc 6 {align = 2} : (i16) -> i16
  blit %x, %y {size = 6} : (i16, i16) -> ()
  ret 0
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 2}, assignment.registers) == 15);
  CHECK(selector.size_in_bytes({fn.start(), 2}, assignment.registers) == 15);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 record argument selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep. Each level overwrites its copies of %s and %t, then reads both after its calls, so
  // a missing copy changes the result. The first call passes %s itself, and %u through a pointer with an unknown base.
  // The second passes %s through such a pointer, and %t itself. Each term of %h has a different weight, so a swapped
  // value changes the result.
  constexpr std::string_view il = R"(!five = { [5 x i8] }
!pair = { i16, i16 }
define @f(%a: i16, %s: i16 {byval = !five}, %t: i16 {byval = !pair}, %n: i16) -> i16 {
^start:
  %u = alloc 4 {align = 2} : (i16) -> i16
  %s0 = load.u8 %s : (i16) -> i16
  %s4p = add %s, 4 : (i16, i16) -> i16
  %s4 = load.u8 %s4p : (i16) -> i16
  %t0 = load %t : (i16) -> i16
  %t2p = add %t, 2 : (i16, i16) -> i16
  %t2 = load %t2p : (i16) -> i16
  %g1 = add %s0, %s0 : (i16, i16) -> i16
  %h = add %g1, %s0 : (i16, i16) -> i16
  %h = add %h, %s4 : (i16, i16) -> i16
  %g2 = add %h, %h : (i16, i16) -> i16
  %h = add %g2, %h : (i16, i16) -> i16
  %h = add %h, %t0 : (i16, i16) -> i16
  %g3 = add %h, %h : (i16, i16) -> i16
  %h = add %g3, %h : (i16, i16) -> i16
  %h = add %h, %t2 : (i16, i16) -> i16
  %g4 = add %h, %h : (i16, i16) -> i16
  %h = add %g4, %h : (i16, i16) -> i16
  %h = add %h, %a : (i16, i16) -> i16
  store.i8 %n, %s : (i16, i16) -> ()
  store.i8 %a, %s4p : (i16, i16) -> ()
  store %n, %t : (i16, i16) -> ()
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  ret %h

^recurse:
  store %a, %u : (i16, i16) -> ()
  %u2 = add %u, 2 : (i16, i16) -> i16
  store %h, %u2 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %ps = add %s, %zero : (i16, i16) -> i16
  %pu = add %u, %zero : (i16, i16) -> i16
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %n : (i16, i16) -> i16
  %r = call @f(%k, %s, %pu, %m) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  %q = call @f(%k, %ps, %t, 0) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  %s1 = load.u8 %s : (i16) -> i16
  %t1 = load %t : (i16) -> i16
  %u0 = load %u : (i16) -> i16
  %g5 = add %h, %h : (i16, i16) -> i16
  %h = add %g5, %h : (i16, i16) -> i16
  %h = add %h, %r : (i16, i16) -> i16
  %g6 = add %h, %h : (i16, i16) -> i16
  %h = add %g6, %h : (i16, i16) -> i16
  %h = add %h, %q : (i16, i16) -> i16
  %g7 = add %h, %h : (i16, i16) -> i16
  %h = add %g7, %h : (i16, i16) -> i16
  %h = add %h, %s1 : (i16, i16) -> i16
  %g8 = add %h, %h : (i16, i16) -> i16
  %h = add %g8, %h : (i16, i16) -> i16
  %h = add %h, %t1 : (i16, i16) -> i16
  %g9 = add %h, %h : (i16, i16) -> i16
  %h = add %g9, %h : (i16, i16) -> i16
  %h = add %h, %u0 : (i16, i16) -> i16
  %g10 = add %h, %h : (i16, i16) -> i16
  %h = add %g10, %h : (i16, i16) -> i16
  %h = add %h, %k : (i16, i16) -> i16
  ret %h
}
define @main() -> i16 {
^start:
  %s = alloc 5 {align = 2} : (i16) -> i16
  %t = alloc 4 {align = 2} : (i16) -> i16
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store.i8 5, %s4 : (i16, i16) -> ()
  store 1543, %t : (i16, i16) -> ()
  %t2 = add %t, 2 : (i16, i16) -> i16
  store 2057, %t2 : (i16, i16) -> ()
  %r = call @f(-16657, %s, %t, 3) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  ret %r
}
)";
  // The argument area holds %s in three words, %t in two and %n in one. The bytes of %s are 1 through 5, and those of
  // %t 6 through 9.
  constexpr std::string_view caller = R"(main:    SUBSP   12,i
         LDWA    0x0102,i
         STWA    0,s
         LDWA    0x0304,i
         STWA    2,s
         LDWA    0x0500,i
         STWA    4,s
         LDWA    0x0607,i
         STWA    6,s
         LDWA    0x0809,i
         STWA    8,s
         LDWA    3,i
         STWA    10,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   12,i
         RET
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 record result selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep and returns a 5-byte record. It passes the first call's result to the second call,
  // and reads both results after that call, so each needs its own memory. The third call discards its result, so only
  // its store into %w matters. The call of @g takes no record, so only its result makes us save the register holding
  // its argument. At the last level @f returns %out, and at the others a pointer to %out with an unknown base. Each
  // term of %h has a different weight, so a swapped value changes the result.
  constexpr std::string_view il = R"(!five = { [5 x i8] }
!pair = { i16, i16 }
define @f(%a: i16, %s: i16 {byval = !five}, %p: i16, %n: i16) -> !five {
^start:
  %out = alloc 5 {align = 2} : (i16) -> i16
  %w = alloc 2 {align = 2} : (i16) -> i16
  store %a, %p : (i16, i16) -> ()
  %s0 = load %s : (i16) -> i16
  %s2p = add %s, 2 : (i16, i16) -> i16
  %s2 = load %s2p : (i16) -> i16
  %s4p = add %s, 4 : (i16, i16) -> i16
  %s4 = load.u8 %s4p : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  %b0 = add %s2, %a : (i16, i16) -> i16
  store %b0, %out : (i16, i16) -> ()
  %o2 = add %out, 2 : (i16, i16) -> i16
  store %s0, %o2 : (i16, i16) -> ()
  %b4 = add %s4, %a : (i16, i16) -> i16
  %o4 = add %out, 4 : (i16, i16) -> i16
  store.i8 %b4, %o4 : (i16, i16) -> ()
  ret %out

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %n : (i16, i16) -> i16
  %d = add %k, %s0 : (i16, i16) -> i16
  %r = call @f(%k, %s, %w, %m) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %q = call @f(%a, %r, %w, %m) : (i16, i16 {byval = !five}, i16, i16) -> !five
  call @f(%d, %s, %w, 0) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %e = add %a, %m : (i16, i16) -> i16
  %v = call @g(%e) : (i16) -> !pair
  %v0 = load %v : (i16) -> i16
  %v2p = add %v, 2 : (i16, i16) -> i16
  %v2 = load %v2p : (i16) -> i16
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %r4p = add %r, 4 : (i16, i16) -> i16
  %r4 = load.u8 %r4p : (i16) -> i16
  %q0 = load %q : (i16) -> i16
  %q2p = add %q, 2 : (i16, i16) -> i16
  %q2 = load %q2p : (i16) -> i16
  %q4p = add %q, 4 : (i16, i16) -> i16
  %q4 = load.u8 %q4p : (i16) -> i16
  %w0 = load %w : (i16) -> i16
  %g1 = add %r0, %r0 : (i16, i16) -> i16
  %h = add %g1, %r0 : (i16, i16) -> i16
  %h = add %h, %r2 : (i16, i16) -> i16
  %g2 = add %h, %h : (i16, i16) -> i16
  %h = add %g2, %h : (i16, i16) -> i16
  %h = add %h, %r4 : (i16, i16) -> i16
  %g3 = add %h, %h : (i16, i16) -> i16
  %h = add %g3, %h : (i16, i16) -> i16
  %h = add %h, %q0 : (i16, i16) -> i16
  %g4 = add %h, %h : (i16, i16) -> i16
  %h = add %g4, %h : (i16, i16) -> i16
  %h = add %h, %q2 : (i16, i16) -> i16
  %g5 = add %h, %h : (i16, i16) -> i16
  %h = add %g5, %h : (i16, i16) -> i16
  %h = add %h, %q4 : (i16, i16) -> i16
  %g6 = add %h, %h : (i16, i16) -> i16
  %h = add %g6, %h : (i16, i16) -> i16
  %h = add %h, %w0 : (i16, i16) -> i16
  %g7 = add %h, %h : (i16, i16) -> i16
  %h = add %g7, %h : (i16, i16) -> i16
  %h = add %h, %v0 : (i16, i16) -> i16
  %g8 = add %h, %h : (i16, i16) -> i16
  %h = add %g8, %h : (i16, i16) -> i16
  %h = add %h, %v2 : (i16, i16) -> i16
  store %h, %out : (i16, i16) -> ()
  %x = add %q0, %k : (i16, i16) -> i16
  %x = add %x, %d : (i16, i16) -> i16
  %p2 = add %out, 2 : (i16, i16) -> i16
  store %x, %p2 : (i16, i16) -> ()
  %y = add %r4, %n : (i16, i16) -> i16
  %p4 = add %out, 4 : (i16, i16) -> i16
  store.i8 %y, %p4 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %pout = add %out, %zero : (i16, i16) -> i16
  ret %pout
}
define @g(%a: i16) -> !pair {
^start:
  %out = alloc 4 {align = 2} : (i16) -> i16
  store %a, %out : (i16, i16) -> ()
  %b = add %a, %a : (i16, i16) -> i16
  %o2 = add %out, 2 : (i16, i16) -> i16
  store %b, %o2 : (i16, i16) -> ()
  ret %out
}
define @main() -> i16 {
^start:
  %s = alloc 5 {align = 2} : (i16) -> i16
  %w = alloc 2 {align = 2} : (i16) -> i16
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store.i8 5, %s4 : (i16, i16) -> ()
  %r = call @f(7, %s, %w, 2) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %r4p = add %r, 4 : (i16, i16) -> i16
  %r4 = load.u8 %r4p : (i16) -> i16
  %w0 = load %w : (i16) -> i16
  %h = add %r4, %r4 : (i16, i16) -> i16
  %h = add %h, %r0 : (i16, i16) -> i16
  %h = add %h, %h : (i16, i16) -> i16
  %h = add %h, %r2 : (i16, i16) -> i16
  %h = add %h, %h : (i16, i16) -> i16
  %h = add %h, %w0 : (i16, i16) -> i16
  ret %h
}
)";
  // The argument area takes 12 bytes, followed by the result's 6 and %w's 2. Return 8 * byte 4 + 4 * word 0 + 2 * word
  // 2 of the result, plus %w, in A. g implements @g.
  constexpr std::string_view caller = R"(main:    SUBSP   20,i
         MOVSPA
         ADDA    12,i
         STWA    0,s
         LDWA    0x0102,i
         STWA    2,s
         LDWA    0x0304,i
         STWA    4,s
         LDWA    0x0500,i
         STWA    6,s
         MOVSPA
         ADDA    18,i
         STWA    8,s
         LDWA    2,i
         STWA    10,s
         LDWA    7,i
         CALL    f
         LDWA    15,s
         ANDA    0x00FF,i
         ASLA
         ADDA    12,s
         ASLA
         ADDA    14,s
         ASLA
         ADDA    18,s
         ADDSP   20,i
         RET
g:       STWA    2,sf
         ASLA
         LDWX    2,i
         STWA    2,sfx
         RET
)";
  check_random_assignments(il, caller);
}
