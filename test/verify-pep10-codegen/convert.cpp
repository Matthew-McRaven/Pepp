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

TEST_CASE("Pep/10 conversion selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f extends 8-, 16- and 32-bit values of both signs, truncates wide values, and loads 1, 2 and 4 bytes into wider
  // classes. It loads every non-constant source from @mem, since a copied constant would be an immediate at each use.
  // The high bytes of %b and %c are neither 0x00 nor 0xFF. %b and %h stay live after their first conversion, so it
  // cannot reuse their registers. The last three loads go through a pointer with an unknown base. Each word at @res has
  // a different weight in %s, so a misplaced word changes the result.
  constexpr std::string_view il = R"(@mem = global <{
  i16 23168, i16 -23169, i16 -30000, i16 4660, i16 -30875, i16 17185,
  i16 4660, i16 22136, i16 291, i16 17767, i16 -30293, i16 -12817
}>
@res = global <{ [150 x i8] zeroinitializer }>
define @f() -> i16 {
^start:
  %b = load @mem : (i16) -> i16
  %c = load @mem+2 : (i16) -> i16
  %h = load @mem+4 : (i16) -> i16
  %g = load @mem+6 : (i16) -> i16
  %w = load @mem+8 : (i16) -> i32
  %y = load @mem+12 : (i16) -> i32
  %q = load @mem+16 : (i16) -> i64
  %e0 = ext.s8 %b : (i16) -> i16
  %e1 = ext.s8 %c : (i16) -> i32
  %e2 = ext.s8 %b : (i16) -> i64
  %e3 = ext.u8 %b : (i16) -> i16
  %e4 = ext.u8 %c : (i16) -> i32
  %e5 = ext.u8 %b : (i16) -> i64
  %e6 = ext.s16 %h : (i16) -> i32
  %e7 = ext.s16 %g : (i16) -> i64
  %e8 = ext.u16 %h : (i16) -> i32
  %e9 = ext.u16 %h : (i16) -> i64
  %e10 = ext.s32 %w : (i32) -> i64
  %e11 = ext.s32 %y : (i32) -> i64
  %e12 = ext.u32 %w : (i32) -> i64
  %k0 = ext.s8 23280 : (i16) -> i32
  %k1 = ext.s32 -2 : (i32) -> i64
  %t0 = trunc %w : (i32) -> i16
  %t1 = trunc %q : (i64) -> i16
  %t2 = trunc %q : (i64) -> i32
  %t3 = trunc -81985529216486896 : (i64) -> i32
  %t4 = trunc 305419896 : (i32) -> i16
  %l0 = load.s8 @mem+1 : (i16) -> i32
  %l1 = load.u8 @mem+1 : (i16) -> i64
  %l2 = load.u16 @mem+4 : (i16) -> i64
  %l3 = load.u32 @mem+8 : (i16) -> i64
  %zero = sub %h, %h : (i16, i16) -> i16
  %p = add @mem, %zero : (i16, i16) -> i16
  %p1 = add %p, 1 : (i16, i16) -> i16
  %p4 = add %p, 4 : (i16, i16) -> i16
  %p8 = add %p, 8 : (i16, i16) -> i16
  %l4 = load.s8 %p1 : (i16) -> i64
  %l5 = load.s16 %p4 : (i16) -> i32
  %l6 = load.s32 %p8 : (i16) -> i64
  store %e0, @res : (i16, i16) -> ()
  store.i32 %e1, @res+2 : (i32, i16) -> ()
  store.i64 %e2, @res+6 : (i64, i16) -> ()
  store %e3, @res+14 : (i16, i16) -> ()
  store.i32 %e4, @res+16 : (i32, i16) -> ()
  store.i64 %e5, @res+20 : (i64, i16) -> ()
  store.i32 %e6, @res+28 : (i32, i16) -> ()
  store.i64 %e7, @res+32 : (i64, i16) -> ()
  store.i32 %e8, @res+40 : (i32, i16) -> ()
  store.i64 %e9, @res+44 : (i64, i16) -> ()
  store.i64 %e10, @res+52 : (i64, i16) -> ()
  store.i64 %e11, @res+60 : (i64, i16) -> ()
  store.i64 %e12, @res+68 : (i64, i16) -> ()
  store.i32 %k0, @res+76 : (i32, i16) -> ()
  store.i64 %k1, @res+80 : (i64, i16) -> ()
  store %t0, @res+88 : (i16, i16) -> ()
  store %t1, @res+90 : (i16, i16) -> ()
  store.i32 %t2, @res+92 : (i32, i16) -> ()
  store.i32 %t3, @res+96 : (i32, i16) -> ()
  store %t4, @res+100 : (i16, i16) -> ()
  store.i32 %l0, @res+102 : (i32, i16) -> ()
  store.i64 %l1, @res+106 : (i64, i16) -> ()
  store.i64 %l2, @res+114 : (i64, i16) -> ()
  store.i64 %l3, @res+122 : (i64, i16) -> ()
  store.i64 %l4, @res+130 : (i64, i16) -> ()
  store.i32 %l5, @res+138 : (i32, i16) -> ()
  store.i64 %l6, @res+142 : (i64, i16) -> ()
  %n = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %at = add @res, %n : (i16, i16) -> i16
  %v = load %at : (i16) -> i16
  %d = add %s, %s : (i16, i16) -> i16
  %s = add %d, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %n = add %n, 2 : (i16, i16) -> i16
  brif cmp.ne %n, 150 : (i16, i16), ^sum, ^done

^done:
  ret %s
}
define @main() -> i16 {
^start:
  %r = call @f() : () -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    CALL    f
         RET
mem:     .WORD   0x5A80
         .WORD   0xA57F
         .WORD   0x8AD0
         .WORD   0x1234
         .WORD   0x8765
         .WORD   0x4321
         .WORD   0x1234
         .WORD   0x5678
         .WORD   0x0123
         .WORD   0x4567
         .WORD   0x89AB
         .WORD   0xCDEF
res:     .BLOCK  150
)";
  check_random_assignments(il, caller, 25);

  // Selects only LDBr and STWr for an ext.u8 of a value in a slot.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%p: i16) -> i16 {
^start:
  %a = load %p : (i16) -> i16
  %b = ext.u8 %a : (i16) -> i16
  ret %b
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 1}) == 6);
}
