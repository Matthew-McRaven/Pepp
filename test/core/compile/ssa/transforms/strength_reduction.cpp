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

using namespace pepp::tc::ssa;

namespace {
// Fails unless the counters match and sum to the total, so list every nonzero counter.
void check_counters(const pepp::tc::observe::FunctionRecord &record,
                    std::initializer_list<std::pair<StrengthReductionCounter, u64>> expected) {
  u64 sum = 0;
  for (const auto &[counter, value] : expected) {
    CAPTURE(pass_counter_name(strength_reduction_counter_names, std::to_underlying(counter)));
    CHECK(counter_value(record, counter) == value);
    sum += value;
  }
  CHECK(counter_value(record, StrengthReductionCounter::StrengthReductions) == sum);
}
} // namespace

TEST_CASE("IL strength reduction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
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
  %undef10 = mul undef, 10 : (i16, i16) -> i16
  ret %mul4
}
)",
                               pepp::tc::Pass::StrengthReduction);
  check_counters(record, {{StrengthReductionCounter::Pow2DivisionsExpanded, 8},
                          {StrengthReductionCounter::Pow2MulsShifted, 3},
                          {StrengthReductionCounter::MulsDecomposed, 3},
                          {StrengthReductionCounter::RemaindersDecomposed, 1}});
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
  %undef10 = mul undef, 10 : (i16, i16) -> i16
  ret %mul4
}
)");

  // Nothing changes %addend (an add reads it), %outside (200 does not fit in s8) or %word (the store writes 16 bits).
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
  %byte = ext.u8 %p : (i16) -> i16
  store.i8 %byte, %p : (i16, i16) -> ()
  %word = ext.u8 %p : (i16) -> i16
  store %word, %p : (i16, i16) -> ()
  %s = load.s8 %p : (i16) -> i16
  %char = ext.u8 %s : (i16) -> i16
  store.i8 %char, %p : (i16, i16) -> ()
  brif %low, ^one, ^two
^one:
  ret %ne
^two:
  ret %eq
}
)",
                                 pepp::tc::Pass::StrengthReduction);
  check_counters(compared, {{StrengthReductionCounter::DemandedBitsSimplified, 5}});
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
  %byte = copy %p : (i16) -> i16
  store.i8 %byte, %p : (i16, i16) -> ()
  %word = ext.u8 %p : (i16) -> i16
  store %word, %p : (i16, i16) -> ()
  %s = load.u8 %p : (i16) -> i16
  %char = copy %s : (i16) -> i16
  store.i8 %char, %p : (i16, i16) -> ()
  brif %low, ^one, ^two

^one:
  ret %ne

^two:
  ret %eq
}
)");
}
