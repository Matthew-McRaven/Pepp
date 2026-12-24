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

#include "core/compile/ir_ssa/transforms/strength_reduction.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"

TEST_CASE("IL strength reduction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  const auto record = run_pass(R"(define @f(%a: i16, %b: i32, %f: f32) -> i16 {
^start:
  %mul4 = mul %a, 4 : (i16, i16) -> i16
  %mul8 = mul 8, %a : (i16, i16) -> i16
  %wide = mul %b, 65536 : (i32, i32) -> i32
  %udiv8 = udiv %a, 8 : (i16, i16) -> i16
  %urem8 = urem %a, 8 : (i16, i16) -> i16
  %udivmin = udiv %a, -32768 : (i16, i16) -> i16
  %mul3 = mul %a, 3 : (i16, i16) -> i16
  %rem8 = rem %a, 8 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %div8 = div %a, 8 : (i16, i16) -> i16
  %half = div %b, 2 : (i32, i32) -> i32
  %div1 = div %a, 1 : (i16, i16) -> i16
  %rem1 = rem %a, 1 : (i16, i16) -> i16
  %divmin = div %a, -32768 : (i16, i16) -> i16
  %fmul = mul %f, 4 : (f32, f32) -> f32
  %mul31 = mul %a, 31 : (i16, i16) -> i16
  %mul100 = mul %a, 100 : (i16, i16) -> i16
  %wide100 = mul %b, 100 : (i32, i32) -> i32
  %neg = mul %a, -3 : (i16, i16) -> i16
  %div10 = div %a, 10 : (i16, i16) -> i16
  %rem10 = rem %a, 10 : (i16, i16) -> i16
  ; The urem stays, since no udiv precedes it.
  %urem10 = urem %a, 10 : (i16, i16) -> i16
  ret %mul4
}
)",
                               pepp::tc::Pass::StrengthReduction);
  CHECK(counter_value(record, StrengthReductionCounter::StrengthReductions) == 15);
  CHECK(*record.text == R"(define @f(%a: i16, %b: i32, %f: f32) -> i16 {
^start:
  %mul4 = shl %a, 2 : (i16, i16) -> i16
  %mul8 = shl %a, 3 : (i16, i16) -> i16
  %wide = shl %b, 16 : (i32, i16) -> i32
  %udiv8 = shr %a, 3 : (i16, i16) -> i16
  %urem8 = and %a, 7 : (i16, i16) -> i16
  %udivmin = shr %a, 15 : (i16, i16) -> i16
  %0 = shl %a, 1 : (i16, i16) -> i16
  %mul3 = add %0, %a : (i16, i16) -> i16
  %1 = sar %a, 15 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %2 = and %1, 7 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %3 = add %a, %2 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %4 = and %3, -8 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %rem8 = sub %a, %4 {loc = ["f.c", 3, 5]} : (i16, i16) -> i16
  %5 = sar %a, 15 : (i16, i16) -> i16
  %6 = and %5, 7 : (i16, i16) -> i16
  %7 = add %a, %6 : (i16, i16) -> i16
  %div8 = sar %7, 3 : (i16, i16) -> i16
  %8 = shr %b, 31 : (i32, i16) -> i32
  %9 = add %b, %8 : (i32, i32) -> i32
  %half = sar %9, 1 : (i32, i16) -> i32
  %div1 = copy %a : (i16) -> i16
  %rem1 = copy 0 : (i16) -> i16
  %divmin = div %a, -32768 : (i16, i16) -> i16
  %fmul = mul %f, 4 : (f32, f32) -> f32
  %10 = shl %a, 5 : (i16, i16) -> i16
  %mul31 = sub %10, %a : (i16, i16) -> i16
  %11 = shl %a, 1 : (i16, i16) -> i16
  %12 = add %11, %a : (i16, i16) -> i16
  %13 = shl %12, 3 : (i16, i16) -> i16
  %14 = add %13, %a : (i16, i16) -> i16
  %mul100 = shl %14, 2 : (i16, i16) -> i16
  %wide100 = mul %b, 100 : (i32, i32) -> i32
  %neg = mul %a, -3 : (i16, i16) -> i16
  %div10 = div %a, 10 : (i16, i16) -> i16
  %15 = shl %div10, 2 : (i16, i16) -> i16
  %16 = add %15, %div10 : (i16, i16) -> i16
  %17 = shl %16, 1 : (i16, i16) -> i16
  %rem10 = sub %a, %17 : (i16, i16) -> i16
  %urem10 = urem %a, 10 : (i16, i16) -> i16
  ret %mul4
}
)");

  // %addend stays signed because an add reads it, and %outside because 200 is outside s8.
  const auto compared = run_pass(R"(define @g(%p: i16) -> i16 {
^start:
  %c = load.s8 %p : (i16) -> i16
  %ne = cmp.ne %c, 0 : (i16, i16) -> i16
  %eq = cmp.eq -1, %c : (i16, i16) -> i16
  %addend = load.s8 %p : (i16) -> i16
  %sum = add %addend, 1 : (i16, i16) -> i16
  %addend_eq = cmp.eq %addend, 1 : (i16, i16) -> i16
  %outside = load.s8 %p : (i16) -> i16
  %outside_eq = cmp.eq %outside, 200 : (i16, i16) -> i16
  %low = ext.s8 %p : (i16) -> i16
  brif %low, ^one, ^two
^one:
  ret %ne
^two:
  ret %eq
}
)",
                                 pepp::tc::Pass::StrengthReduction);
  CHECK(counter_value(compared, StrengthReductionCounter::StrengthReductions) == 2);
  CHECK(*compared.text == R"(define @g(%p: i16) -> i16 {
^start:
  %c = load.u8 %p : (i16) -> i16
  %ne = cmp.ne %c, 0 : (i16, i16) -> i16
  %eq = cmp.eq 255, %c : (i16, i16) -> i16
  %addend = load.s8 %p : (i16) -> i16
  %sum = add %addend, 1 : (i16, i16) -> i16
  %addend_eq = cmp.eq %addend, 1 : (i16, i16) -> i16
  %outside = load.s8 %p : (i16) -> i16
  %outside_eq = cmp.eq %outside, 200 : (i16, i16) -> i16
  %low = ext.u8 %p : (i16) -> i16
  brif %low, ^one, ^two

^one:
  ret %ne

^two:
  ret %eq
}
)");
}
