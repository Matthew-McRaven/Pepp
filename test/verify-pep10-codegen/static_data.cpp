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
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 static data", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @main computes a weighted sum of every byte in the objects listed by @table. @arr+4 tests an address inside an
  // object. @odd is one byte at an even offset in .data, so only .ALIGN puts @even at an even address. @"größe$"
  // tests non-ASCII letters and a $ in a name, from the label to the linker.
  check_main(R"(@table = constant <{
  i16 @data, i16 44, i16 @.str, i16 6, i16 @arr+4, i16 4, i16 @"größe$", i16 4, i16 @odd, i16 1, i16 @even, i16 2,
  i16 0, i16 0
}>
@data = global <{
  i8 -3, i8 100, i16 -300, i16 4660, i32 -70000, i32 305419896, i64 -81985529216486896, i64 1234567890123456,
  f32 -2.5, f64 0.1, i16 undef
}>
@.str = internal constant <{ [6 x i8] c"\"\\\x001\xff2" }>
@odd = global <{ i8 7 }>
@even = global <{ i16 -2 }> {align = 2}
@arr = internal global <{ i16 1000, i16 -1000, i16 12345, i16 -12345 }>
@"größe$" = global <{ [4 x i8] zeroinitializer }>
define @main() -> i16 {
^start:
  store -23456, @"größe$"+2 : (i16, i16) -> ()
  %s = and @even, 1 : (i16, i16) -> i16
  %entry = copy @table : (i16) -> i16
  jump ^object

^object:
  %p = load %entry : (i16) -> i16
  %at = add %entry, 2 : (i16, i16) -> i16
  %n = load %at : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^done, ^byte

^byte:
  %v = load.u8 %p : (i16) -> i16
  %d = add %s, %s : (i16, i16) -> i16
  %s = add %d, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %p = add %p, 1 : (i16, i16) -> i16
  %n = sub %n, 1 : (i16, i16) -> i16
  brif cmp.ne %n, 0 : (i16, i16), ^byte, ^next

^next:
  %entry = add %entry, 4 : (i16, i16) -> i16
  jump ^object

^done:
  ret %s
}
)");

  tac::Module module;
  support::SourceFileTable sources;
  parse_module(R"(@k = constant <{ i16 258 }>
@.str = internal constant <{ [3 x i8] c"hi\x00" }>
@a = global <{ i32 -2 }> {align = 4}
@b = internal global <{ i8 5, [2 x i8] zeroinitializer, i16 undef, i16 @a+2 }>
@z = global <{ [3 x i8] zeroinitializer }>
)",
               module, sources);
  asmb::Context ctx;
  asmb::Streamer<asmb_pep::Instruction> streamer{ctx};
  backend::pep10::define_symbols(ctx, module);
  backend::pep10::append_data(module, streamer);
  CHECK(context_source(ctx) == R"(         .SECTION ".rodata", "r"
         .EXPORT k
k:
         .WORD   0x0102
         .SIZE   k, 2
.L.str:
         .ASCII  "hi\0"
         .SECTION ".data", "rw"
         .ALIGN  4
         .EXPORT a
a:
         .WORD   0xFFFF
         .WORD   0xFFFE
         .SIZE   a, 4
b:
         .BYTE   0x05
         .BLOCK  2
         .BLOCK  2
         .WORD   a+2
         .SIZE   b, 7
         .SECTION ".bss", "rwz"
         .EXPORT z
z:
         .BLOCK  3
         .SIZE   z, 3)");
}
